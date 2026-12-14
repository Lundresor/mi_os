/* Read-only diagnostics for the current page's font resources. */
static void pdiag_tok(pdf_scan s,pdf_tok t,char *out,unsigned cap){unsigned n=0;for(unsigned i=t.a;i<t.b&&n+1<cap;i++){unsigned c=s.p[i];out[n++]=(c>=32&&c<127)?c:' ';}out[n]=0;}
static void pdiag_value(pdf_scan f,const char *key,char *out,unsigned cap){pdf_scan q,r;pdf_tok t;unsigned id;out[0]=0;if(pdf_dict(f,key,&q)){cpy_k(out,"(ausente)",cap);return;}r=q;if(pdf_ref(&r,&id)&&pdf_obj(id,&r))q=r;if(!pdf_next(&q,&t)){cpy_k(out,"(invalido)",cap);return;}if(pdf_eq(q,t,"<<")){pdf_scan v=q;v.i=t.a;if(!pdf_dict(v,"/BaseEncoding",&r)&&pdf_next(&r,&t)){pdiag_tok(r,t,out,cap);}else cpy_k(out,"Diccionario sin BaseEncoding",cap);return;}pdiag_tok(q,t,out,cap);}
static void pdiag_number(int y,const char *label,unsigned n){char b[12];pdf_ui_num(b,n);ex_text(y,0,42,label,ui_attr);ex_text(y,43,36,b,ui_attr);}
static void pdiag_field(int y,pdf_scan f,const char *key){char b[66];pdiag_value(f,key,b,sizeof b);ex_text(y,0,15,key,ui_attr);ex_text(y,15,65,b,ui_attr);}
static void pdiag_snippet(const uint8_t *p,unsigned n,unsigned at){if(at>n)at=n;unsigned i=at>120?at-120:0;for(int y=16;y<=21;y++){char b[79];unsigned j=0;while(i<n&&j<78){unsigned c=p[i++];if(c==10)break;if(c==13)continue;b[j++]=c>=32&&c<127?c:'.';}b[j]=0;ex_text(y,0,80,b,ui_attr);}}
static void pdf_diag(unsigned pg){
    pdf_scan page,dict,q,f;pdf_tok t;unsigned count=0,sel=0,usage_view=1;static pdf_scan values[64];static char names[64][80];
    if(pg>=pdf_count||!pdf_obj(pdf_pages[pg],&page))return;
    pdf_page_fonts(page);unsigned chars=pdf_len,unknown=0;for(unsigned i=0;i<chars;i++)if(pdf_text[i]=='?')unknown++;
    if(pdf_have_fonts){dict=pdf_fonts;if(pdf_next(&dict,&t)&&pdf_eq(dict,t,"<<")){while(count<64&&pdf_next(&dict,&t)&&!pdf_eq(dict,t,">>")){if(dict.p[t.a]!='/')break;pdiag_tok(dict,t,names[count],80);values[count++]=dict;if(!pdf_value(&dict,0))break;}}}
    for(;;){ex_screen(" ARGOS PDF | DIAGNOSTICO DE FUENTES (solo lectura)");pdiag_number(1,"Pagina PDF",pg+1);pdiag_number(2,"Caracteres ? visibles (incluye literales)",unknown);pdiag_number(3,"Fuentes de recursos (max. 64)",count);
        if(!count){ex_text(6,0,80,"No se encontraron fuentes en los recursos directos de la pagina.",ui_attr);}else{char b[12];pdf_ui_num(b,sel+1);ex_text(4,0,8,b,ui_attr);ex_text(4,9,70,names[sel],0x1f);f=values[sel];q=f;pdf_diag_cmap_line=0;unsigned id=0,ref=0;if(pdf_ref(&q,&id))pdiag_number(5,"Objeto fuente",id);if(pdf_deref_dict(&f)){
            pdiag_field(6,f,"/Subtype");pdiag_field(7,f,"/BaseFont");pdiag_field(8,f,"/Encoding");int rc=pdf_dict(f,"/ToUnicode",&q);if(rc==-1)ex_text(9,0,80,"ToUnicode: ausente",ui_attr);else if(rc||!pdf_ref(&q,&ref))ex_text(9,0,80,"ToUnicode: referencia no admitida",0x4f);else{pdiag_number(9,"Objeto ToUnicode",ref);const uint8_t *p;unsigned n=0;pdf_scan obj;if(pdf_obj(ref,&obj))pdiag_field(10,obj,"/Filter");if(!pdf_stream_data(ref,pdf_mapbuf,PDF_MAPBUF,&p,&n))ex_text(11,0,80,"ToUnicode: error al leer/descomprimir el flujo",0x4f);else{int ok=pdf_cmap(p,n);ex_text(11,0,80,ok?"ToUnicode: CMap aceptado":"ToUnicode: CMap rechazado",ok?ui_attr:0x4f);pdiag_number(12,"Bytes del CMap",n);pdiag_number(13,"Correspondencias interpretadas",pdf_mapped);if(!ok){pdiag_number(14,"Posicion de fallo CMap",pdf_diag_cmap_at);pdiag_number(15,"Linea interna del fallo",pdf_diag_cmap_line);}else pdiag_number(14,"Rangos de codigos",pdf_nranges);if(!ok)pdiag_snippet(p,n,pdf_diag_cmap_at);}}
            if(!pdf_diag_cmap_line||usage_view){pdf_font_usage *u=&pdf_usage[id<PDF_OBJS?id:0];
                pdiag_number(15,"Codigos usados en esta pagina",u->used);
                pdiag_number(16,"Por ToUnicode",u->mapped);
                pdiag_number(17,"Por codificacion alternativa",u->fallback);
                pdiag_number(18,"Sin correspondencia",u->missing);
                pdiag_number(19,"Unicode no representable",u->unsupported);
                pdiag_number(20,"Codigo/rango no valido",u->invalid);
                if(u->first_kind){char v[79],n[12];unsigned w=0;const char *lab="Primer fallo: codigo decimal ";while(*lab)v[w++]=*lab++;pdf_ui_num(n,u->first_code);for(unsigned j=0;n[j];j++)v[w++]=n[j];lab=" / bytes ";while(*lab)v[w++]=*lab++;pdf_ui_num(n,u->first_width);for(unsigned j=0;n[j];j++)v[w++]=n[j];if(u->first_kind==2){lab=" / Unicode dec ";while(*lab)v[w++]=*lab++;pdf_ui_num(n,u->first_unicode);for(unsigned j=0;n[j];j++)v[w++]=n[j];}v[w]=0;ex_text(21,0,80,v,0x4f);}
            }
            if(pdf_simple_encoding(f))ex_text(22,0,80,"Codificacion simple: aceptada",ui_attr);else ex_text(22,0,80,"Codificacion simple: no disponible o no compatible",ui_attr);
        }else ex_text(6,0,80,"Diccionario de fuente no disponible",0x4f);}
        pdiag_number(23,"Codigos sin fuente identificada",pdf_usage[0].used);ex_text(24,0,80," Flechas: fuente | V: uso/error CMap | Esc/F10: volver",0x1f);int k=ex_key();if(k==27||k==309)return;if(k=='v'||k=='V')usage_view=!usage_view;if(count&&(k==258||k==256)&&sel)sel--;if(count&&(k==259||k==257)&&sel+1<count)sel++;
    }
}
