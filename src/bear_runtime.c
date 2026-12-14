#include <stddef.h>
void *memcpy(void *d,const void *s,size_t n){unsigned char *a=d;const unsigned char*b=s;while(n--)*a++=*b++;return d;}
void *memset(void*d,int c,size_t n){unsigned char*a=d;while(n--)*a++=c;return d;}
void *memmove(void*d,const void*s,size_t n){unsigned char*a=d;const unsigned char*b=s;if((size_t)a<(size_t)b)return memcpy(d,s,n);while(n){n--;a[n]=b[n];}return d;}
int memcmp(const void*d,const void*s,size_t n){const unsigned char*a=d,*b=s;while(n--){if(*a!=*b)return *a-*b;a++;b++;}return 0;}
size_t strlen(const char*s){size_t n=0;while(s[n])n++;return n;}
int strcmp(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return (unsigned char)*a-(unsigned char)*b;}
