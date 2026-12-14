/* Standard Security Handler R2-R6, read-only. No password recovery.
 * Uses the project's BearSSL for MD5 and AES; RC4 only for legacy PDF reading.
 * Normalize decrypted direct objects into a bounded private RAM buffer.
 */
#include "bearssl.h"
#define PDF_SEC_CAP (8u*1024u*1024u)
static uint8_t pdf_sec_ram[PDF_SEC_CAP];
static unsigned pdf_sec_used,pdf_sec_offsets[PDF_OBJS];
static int pdf_sec_status; /* 0 ordinary, 1 password required, 2 unsupported, 3 unlocked */
static const uint8_t pdf_sec_pad[32]={0x28,0xbf,0x4e,0x5e,0x4e,0x75,0x8a,0x41,0x64,0,0x4e,0x56,0xff,0xfa,1,8,0x2e,0x2e,0,0xb6,0xd0,0x68,0x3e,0x80,0x2f,0x0c,0xa9,0xfe,0x64,0x53,0x69,0x7a};
typedef struct {unsigned r,klen,stm,str,metadata,encid,idlen;uint32_t perm;uint8_t o[48],u[48],id[256],key[32],oe[32],ue[32],perms[16];} pdf_sec;
static void ps_wipe(void *p,unsigned n){volatile uint8_t *q=p;while(n--)*q++=0;}
static void ps_copy(uint8_t *d,const uint8_t *s,unsigned n){for(unsigned i=0;i<n;i++)d[i]=s[i];}
static void pdf_sec_clear(void){if(pdf_sec_used)ps_wipe(pdf_sec_ram,pdf_sec_used);pdf_sec_used=0;pdf_sec_status=0;}
static int ps_eq(const uint8_t *a,const uint8_t *b,unsigned n){unsigned d=0;for(unsigned i=0;i<n;i++)d|=a[i]^b[i];return !d;}
static void ps_md5(const void *p,unsigned n,uint8_t *out){br_md5_context h;br_md5_init(&h);br_md5_update(&h,p,n);br_md5_out(&h,out);ps_wipe(&h,sizeof h);}
static void ps_rc4(uint8_t *p,unsigned n,const uint8_t *key,unsigned klen){uint8_t s[256];unsigned j=0,i=0;for(unsigned k=0;k<256;k++)s[k]=(uint8_t)k;for(unsigned k=0;k<256;k++){j=(j+s[k]+key[k%klen])&255;uint8_t v=s[k];s[k]=s[j];s[j]=v;}j=0;while(n--){i=(i+1)&255;j=(j+s[i])&255;uint8_t v=s[i];s[i]=s[j];s[j]=v;*p++^=s[(s[i]+s[j])&255];}ps_wipe(s,sizeof s);}
static int ps_bytes(pdf_scan s,pdf_tok t,uint8_t *out,unsigned cap,unsigned *n){
    if(t.b<t.a+2)return 0;unsigned i=t.a+1,end=t.b-1,w=0;
    if(s.p[t.a]=='<'&&s.p[end]=='>'&&s.p[i]!='<'){int hi=-1;while(i<end){unsigned c=s.p[i++];if(pdf_ws(c))continue;int h=pdf_hex(c);if(h<0)return 0;if(hi<0)hi=h;else{if(w==cap)return 0;out[w++]=(uint8_t)(hi*16+h);hi=-1;}}if(hi>=0){if(w==cap)return 0;out[w++]=(uint8_t)(hi*16);}}
    else if(s.p[t.a]=='('&&s.p[end]==')'){while(i<end){unsigned c=s.p[i++];if(c=='\\'){if(i>=end)return 0;c=s.p[i++];if(c=='\n')continue;if(c=='\r'){if(i<end&&s.p[i]=='\n')i++;continue;}if(c=='n')c=10;else if(c=='r')c=13;else if(c=='t')c=9;else if(c=='b')c=8;else if(c=='f')c=12;else if(c>='0'&&c<='7'){c-='0';for(unsigned j=0;j<2&&i<end&&s.p[i]>='0'&&s.p[i]<='7';j++)c=c*8+s.p[i++]-'0';}}else if(c=='\r'){if(i<end&&s.p[i]=='\n')i++;c=10;}if(w==cap)return 0;out[w++]=(uint8_t)c;}}
    else return 0;*n=w;return 1;
}
static int ps_num(pdf_scan s,const char *k,unsigned *v){pdf_scan q;return !pdf_dict(s,k,&q)&&pdf_getnum(&q,v);}
static int ps_name(pdf_scan s,const char *k,const char *v){pdf_scan q;pdf_tok t;return !pdf_dict(s,k,&q)&&pdf_next(&q,&t)&&pdf_eq(q,t,v);}
static int ps_entry_bytes(pdf_scan s,const char *k,uint8_t *out,unsigned cap,unsigned *n){pdf_scan q;pdf_tok t;return !pdf_dict(s,k,&q)&&pdf_next(&q,&t)&&ps_bytes(q,t,out,cap,n);}
static int ps_cf(pdf_scan s,const char *name,unsigned *mode){pdf_scan q,cf,d,r;pdf_tok t;int rc=pdf_dict(s,name,&q);if(rc==-1){*mode=0;return 1;}if(rc||!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"/Identity")){*mode=0;return 1;}unsigned n=t.b-t.a;if(!n||n>=64||q.p[t.a]!='/')return 0;char key[64];for(unsigned j=0;j<n;j++)key[j]=(char)q.p[t.a+j];key[n]=0;
    if(pdf_dict(s,"/CF",&cf)||pdf_dict(cf,key,&d))return 0;
    if(ps_name(d,"/CFM","/V2"))*mode=1;else if(ps_name(d,"/CFM","/AESV2"))*mode=2;else if(ps_name(d,"/CFM","/AESV3"))*mode=3;else if(ps_name(d,"/CFM","/None"))*mode=0;else return 0;
    rc=pdf_dict(d,"/AuthEvent",&r);if(rc!=-1&&(rc||!pdf_next(&r,&t)||!pdf_eq(r,t,"/DocOpen")))return 0;
    return 1;
}
static int ps_read(pdf_scan tr,pdf_sec *e){pdf_scan q,s;pdf_tok t;unsigned v,bits=40,n;
    if(pdf_dict(tr,"/Encrypt",&q)||!pdf_ref(&q,&e->encid)||pdf_xtype[e->encid]!=1||!pdf_obj(e->encid,&s)||!ps_name(s,"/Filter","/Standard")||!ps_num(s,"/V",&v)||!ps_num(s,"/R",&e->r))return 0;
    int lr=pdf_dict(s,"/Length",&q);if(lr!=-1&&(lr||!pdf_getnum(&q,&bits)))return 0;
    if(e->r==2&&v==1&&bits==40){e->klen=5;e->stm=e->str=1;}
    else if(e->r==3&&v==2&&bits>=40&&bits<=128&&!(bits%8)){e->klen=bits/8;e->stm=e->str=1;}
    else if(e->r==4&&v==4&&bits==128&&ps_cf(s,"/StmF",&e->stm)&&ps_cf(s,"/StrF",&e->str)){e->klen=16;if(e->stm>2||e->str>2||pdf_dict(s,"/EFF",&q)!=-1)return 0;}
    else if((e->r==5||e->r==6)&&v==5&&bits==256&&ps_cf(s,"/StmF",&e->stm)&&ps_cf(s,"/StrF",&e->str)){e->klen=32;if(e->stm!=3||e->str!=3||pdf_dict(s,"/EFF",&q)!=-1)return 0;}
    else return 0;
    unsigned sz=e->r>=5?48:32;
    if(!ps_entry_bytes(s,"/O",e->o,sz,&n)||n!=sz||!ps_entry_bytes(s,"/U",e->u,sz,&n)||n!=sz||pdf_dict(s,"/P",&q)||!pdf_next(&q,&t))return 0;
    int neg=q.p[t.a]=='-';if(neg)t.a++;if(!pdf_uint(q,t,&n)||(neg&&n>0x80000000u))return 0;e->perm=neg?0u-n:n;
    e->metadata=1;int mr=pdf_dict(s,"/EncryptMetadata",&q);if(mr!=-1){if(mr||!pdf_next(&q,&t)||e->r<4)return 0;if(pdf_eq(q,t,"false"))e->metadata=0;else if(!pdf_eq(q,t,"true"))return 0;}
    if(e->r>=5&&(!ps_entry_bytes(s,"/OE",e->oe,32,&n)||n!=32||!ps_entry_bytes(s,"/UE",e->ue,32,&n)||n!=32||!ps_entry_bytes(s,"/Perms",e->perms,16,&n)||n!=16))return 0;
    if(pdf_dict(tr,"/ID",&q)||!pdf_next(&q,&t)||!pdf_eq(q,t,"[")||!pdf_next(&q,&t)||!ps_bytes(q,t,e->id,sizeof e->id,&e->idlen)||!e->idlen)return 0;
    return 1;
}
static void ps_pad(const char *pass,uint8_t p[32]){unsigned n=0;if(pass)while(n<32&&pass[n]){p[n]=(uint8_t)pass[n];n++;}for(unsigned i=n;i<32;i++)p[i]=pdf_sec_pad[i-n];}
static void ps_filekey(pdf_sec *e,const uint8_t p[32]){br_md5_context h;uint8_t b[4],d[16];for(unsigned i=0;i<4;i++)b[i]=(uint8_t)(e->perm>>(8*i));br_md5_init(&h);br_md5_update(&h,p,32);br_md5_update(&h,e->o,32);br_md5_update(&h,b,4);br_md5_update(&h,e->id,e->idlen);if(e->r==4&&!e->metadata){for(unsigned i=0;i<4;i++)b[i]=255;br_md5_update(&h,b,4);}br_md5_out(&h,d);if(e->r>=3)for(unsigned i=0;i<50;i++)ps_md5(d,e->klen,d);ps_copy(e->key,d,e->klen);ps_wipe(d,16);ps_wipe(&h,sizeof h);}
static int ps_user(pdf_sec *e,const uint8_t p[32]){uint8_t d[32],k[16];unsigned n=e->r==2?32:16;ps_filekey(e,p);if(e->r==2)ps_copy(d,pdf_sec_pad,32);else{br_md5_context h;br_md5_init(&h);br_md5_update(&h,pdf_sec_pad,32);br_md5_update(&h,e->id,e->idlen);br_md5_out(&h,d);ps_wipe(&h,sizeof h);}ps_rc4(d,n,e->key,e->klen);if(e->r>=3)for(unsigned i=1;i<20;i++){for(unsigned j=0;j<e->klen;j++)k[j]=e->key[j]^i;ps_rc4(d,n,k,e->klen);}int ok=ps_eq(d,e->u,n);ps_wipe(d,32);ps_wipe(k,16);return ok;}
/* PDF R5/R6 key validation and algorithm 2.B (ASCII password profile). */
static uint8_t ps_r6_work[(127+64+48)*64];
static void ps_sha256_parts(const uint8_t *p,unsigned n,const uint8_t *salt,const uint8_t *u,unsigned un,uint8_t *k){br_sha256_context h;br_sha256_init(&h);br_sha256_update(&h,p,n);br_sha256_update(&h,salt,8);if(un)br_sha256_update(&h,u,un);br_sha256_out(&h,k);ps_wipe(&h,sizeof h);}
static void ps_modern_hash(unsigned r,const uint8_t *p,unsigned n,const uint8_t *salt,const uint8_t *u,unsigned un,uint8_t *out){
    uint8_t k[64],iv[16];unsigned kn=32,round=0,last=0;ps_sha256_parts(p,n,salt,u,un,k);
    if(r==6){do{unsigned unit=n+kn+un,z=unit*64;for(unsigned i=0;i<64;i++){uint8_t *d=ps_r6_work+i*unit;ps_copy(d,p,n);ps_copy(d+n,k,kn);if(un)ps_copy(d+n+kn,u,un);}
        br_aes_ct_cbcenc_keys a;br_aes_ct_cbcenc_init(&a,k,16);ps_copy(iv,k+16,16);br_aes_ct_cbcenc_run(&a,iv,ps_r6_work,z);ps_wipe(&a,sizeof a);
        unsigned mod=0;for(unsigned i=0;i<16;i++)mod=(mod+ps_r6_work[i])%3;last=ps_r6_work[z-1];
        if(mod==0){br_sha256_context h;br_sha256_init(&h);br_sha256_update(&h,ps_r6_work,z);br_sha256_out(&h,k);ps_wipe(&h,sizeof h);kn=32;}
        else if(mod==1){br_sha384_context h;br_sha384_init(&h);br_sha384_update(&h,ps_r6_work,z);br_sha384_out(&h,k);ps_wipe(&h,sizeof h);kn=48;}
        else{br_sha512_context h;br_sha512_init(&h);br_sha512_update(&h,ps_r6_work,z);br_sha512_out(&h,k);ps_wipe(&h,sizeof h);kn=64;}round++;
    }while(round<64||last>round-32);ps_wipe(ps_r6_work,sizeof ps_r6_work);}
    ps_copy(out,k,32);ps_wipe(k,sizeof k);ps_wipe(iv,sizeof iv);
}
static void ps_aes256_cbc(uint8_t *b,unsigned n,const uint8_t *k){br_aes_ct_cbcdec_keys a;uint8_t iv[16]={0};br_aes_ct_cbcdec_init(&a,k,32);br_aes_ct_cbcdec_run(&a,iv,b,n);ps_wipe(&a,sizeof a);ps_wipe(iv,16);}
static int ps_auth_modern(pdf_sec *e,const char *pass){const uint8_t *p=(const uint8_t *)(pass?pass:"");unsigned n=0;while(n<127&&p[n])n++;uint8_t k[32],b[16];int ok=0,owner=0;
    ps_modern_hash(e->r,p,n,e->u+32,0,0,k);if(!ps_eq(k,e->u,32)){ps_modern_hash(e->r,p,n,e->o+32,e->u,48,k);if(!ps_eq(k,e->o,32))goto done;owner=1;}
    ps_modern_hash(e->r,p,n,(owner?e->o:e->u)+40,owner?e->u:0,owner?48:0,k);ps_copy(e->key,owner?e->oe:e->ue,32);ps_aes256_cbc(e->key,32,k);
    ps_copy(b,e->perms,16);ps_aes256_cbc(b,16,e->key);unsigned diff=0;for(unsigned i=0;i<4;i++)diff|=b[i]^((e->perm>>(8*i))&255);for(unsigned i=4;i<8;i++)diff|=b[i]^255;
    diff|=b[8]^(e->metadata?'T':'F');diff|=b[9]^'a';diff|=b[10]^'d';diff|=b[11]^'b';ok=!diff;
 done:ps_wipe(k,32);ps_wipe(b,16);if(!ok)ps_wipe(e->key,32);return ok;
}
static int ps_auth(pdf_sec *e,const char *pass){if(e->r>=5)return ps_auth_modern(e,pass);uint8_t p[32],d[16],k[16];ps_pad(pass,p);int ok=ps_user(e,p);if(!ok){ps_md5(p,32,d);if(e->r>=3)for(unsigned i=0;i<50;i++)ps_md5(d,16,d);ps_copy(p,e->o,32);if(e->r==2)ps_rc4(p,32,d,e->klen);else for(int i=19;i>=0;i--){for(unsigned j=0;j<e->klen;j++)k[j]=d[j]^(unsigned)i;ps_rc4(p,32,k,e->klen);}ok=ps_user(e,p);}ps_wipe(p,32);ps_wipe(d,16);ps_wipe(k,16);if(!ok)ps_wipe(e->key,16);return ok;}
static int ps_decrypt(pdf_sec *e,unsigned id,unsigned mode,uint8_t *buf,unsigned *n){if(!mode)return 1;uint8_t k[25],d[32];unsigned kl;
    if(mode==3){ps_copy(d,e->key,32);kl=32;}else{unsigned z=e->klen;if(z>16)return 0;ps_copy(k,e->key,z);for(unsigned i=0;i<3;i++)k[z++]=(uint8_t)(id>>(8*i));for(unsigned i=0;i<2;i++)k[z++]=(uint8_t)(pdf_gen[id]>>(8*i));if(mode==2){k[z++]='s';k[z++]='A';k[z++]='l';k[z++]='T';}ps_md5(k,z,d);kl=e->klen+5;if(kl>16)kl=16;}int ok=1;
    if(mode==1)ps_rc4(buf,*n,d,kl);else if(mode==2||mode==3){if(*n<32||(*n&15)||(kl!=16&&kl!=32))ok=0;else{br_aes_ct_cbcdec_keys c;uint8_t iv[16];ps_copy(iv,buf,16);br_aes_ct_cbcdec_init(&c,d,kl);br_aes_ct_cbcdec_run(&c,iv,buf+16,*n-16);unsigned pad=buf[*n-1];if(!pad||pad>16||pad>*n-16)ok=0;else{unsigned diff=0;for(unsigned i=0;i<pad;i++)diff|=buf[*n-1-i]^pad;if(diff)ok=0;else{*n-=16+pad;for(unsigned i=0;i<*n;i++)buf[i]=buf[i+16];}}ps_wipe(&c,sizeof c);ps_wipe(iv,16);}}else ok=0;
    ps_wipe(k,sizeof k);ps_wipe(d,sizeof d);return ok;
}
static int ps_put(const void *p,unsigned n){if(n>PDF_SEC_CAP-pdf_sec_used)return 0;ps_copy(pdf_sec_ram+pdf_sec_used,p,n);pdf_sec_used+=n;return 1;}
static int ps_lit(const char *s){unsigned n=0;while(s[n])n++;return ps_put(s,n);}
static int ps_uint(unsigned n){char b[10];unsigned k=0;do{b[k++]=(char)('0'+n%10);n/=10;}while(n);while(k)if(!ps_put(&b[--k],1))return 0;return 1;}
static int ps_token(pdf_sec *e,unsigned id,pdf_scan s,pdf_tok t){unsigned n=t.b-t.a;int str=s.p[t.a]=='('||(s.p[t.a]=='<'&&n>1&&s.p[t.a+1]!='<');if(!str||!e->str)return ps_put(s.p+t.a,n)&&ps_lit(" ");
    if(!ps_bytes(s,t,pdf_buf,PDF_STREAM,&n)||!ps_decrypt(e,id,e->str,pdf_buf,&n)||!ps_lit("<"))return 0;static const char h[]="0123456789abcdef";for(unsigned i=0;i<n;i++){char b[2]={h[pdf_buf[i]>>4],h[pdf_buf[i]&15]};if(!ps_put(b,2))return 0;}return ps_lit("> ");}
static int ps_tokens(pdf_sec *e,unsigned id,pdf_scan s,unsigned end){pdf_tok t;while(s.i<end){if(!pdf_next(&s,&t)||t.b>end||!ps_token(e,id,s,t))return 0;}return s.i==end;}
static int ps_object(pdf_sec *e,unsigned id){pdf_scan s,q,r;pdf_tok t;unsigned len=0,ref;int stream=0;const uint8_t *data=0;
    if(!pdf_obj(id,&s))return 0;q=s;if(!pdf_value(&q,0))return 0;unsigned end=q.i;if(!pdf_next(&q,&t))return 0;
    if(pdf_eq(q,t,"stream")){stream=1;if(pdf_dict(s,"/Length",&r))return 0;pdf_scan a=r;if(pdf_ref(&a,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&r,&len))return 0;
        if(q.i<q.n&&q.p[q.i]=='\r'){q.i++;if(q.i>=q.n||q.p[q.i++]!='\n')return 0;}else if(q.i<q.n&&q.p[q.i]=='\n')q.i++;else return 0;if(len>q.n-q.i||len>PDF_STREAM)return 0;data=q.p+q.i;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream")||!pdf_next(&q,&t))return 0;}
    if(!pdf_eq(q,t,"endobj"))return 0;
    pdf_sec_offsets[id]=pdf_sec_used;if(!ps_uint(id)||!ps_lit(" ")||!ps_uint(pdf_gen[id])||!ps_lit(" obj\n"))return 0;
    if(!stream){if(!ps_tokens(e,id,s,end))return 0;}
    else{ /* Decrypt into separate scratch: dictionary strings use pdf_buf. */
        ps_copy(pdf_filter_scratch,data,len);unsigned mode=(!e->metadata&&ps_name(s,"/Type","/Metadata"))?0:e->stm;if(!ps_decrypt(e,id,mode,pdf_filter_scratch,&len))return 0;
        if(!pdf_next(&s,&t)||!pdf_eq(s,t,"<<")||!ps_lit("<< "))return 0;unsigned found=0;
        for(;;){if(!pdf_next(&s,&t))return 0;if(pdf_eq(s,t,">>"))break;if(s.p[t.a]!='/')return 0;r=s;if(!pdf_value(&r,0))return 0;if(pdf_eq(s,t,"/Length")){if(found++)return 0;}else if(!ps_token(e,id,s,t)||!ps_tokens(e,id,s,r.i))return 0;s=r;}
        if(found!=1||s.i!=end||!ps_lit("/Length ")||!ps_uint(len)||!ps_lit(" >>\nstream\n")||!ps_put(pdf_filter_scratch,len)||!ps_lit("\nendstream\n"))return 0;
    }return ps_lit("\nendobj\n");
}
static int pdf_sec_unlock(pdf_scan tr,const char *pass){pdf_sec e={0};int ok=0;pdf_sec_status=2;pdf_error="Cifrado PDF no compatible (perfil R2-R6).";
    if(!ps_read(tr,&e))goto done;if(!ps_auth(&e,pass)){pdf_sec_status=1;pdf_error="Contrasena PDF requerida o incorrecta.";goto done;}
    pdf_error="PDF cifrado danado o limite de memoria alcanzado.";
    if(!ps_lit("%PDF-1.7\n"))goto done;
    for(unsigned id=1;id<PDF_OBJS;id++){if(id==e.encid)continue;if(pdf_xtype[id]==2)goto done;if(pdf_xtype[id]==1&&!ps_object(&e,id))goto done;}
    for(unsigned id=1;id<PDF_OBJS;id++)if(pdf_xtype[id]==1)pdf_off[id]=pdf_sec_offsets[id];pdf_xtype[e.encid]=3;pdf_off[e.encid]=0;pdf_data=pdf_sec_ram;pdf_size=pdf_sec_used;pdf_sec_status=3;ok=1;
 done:ps_wipe(&e,sizeof e);if(!ok&&pdf_sec_used){ps_wipe(pdf_sec_ram,pdf_sec_used);pdf_sec_used=0;}ps_wipe(pdf_buf,PDF_STREAM);ps_wipe(pdf_filter_scratch,PDF_STREAM);return ok;
}
