#include "model.h"
#include <string.h>
#include <stdlib.h>

bool decode_aht(Sample *s, const uint8_t *f, bool crc_present)
{
    s->valid &= ~CLIMATE;
    if ((f[0] & 0x88) != 0x08) return false;
    if (crc_present) {
        uint8_t crc=0xff;
        for (unsigned i=0;i<6;i++) {
            crc ^= f[i];
            for (unsigned j=0;j<8;j++) crc=(uint8_t)((crc<<1)^((crc&0x80)?0x31:0));
        }
        if (crc != f[6]) return false;
    }
    uint32_t rh=((uint32_t)f[1]<<12)|(f[2]<<4)|(f[3]>>4);
    uint32_t t=((uint32_t)(f[3]&15)<<16)|(f[4]<<8)|f[5];
    s->humidity_dPct=(rh*1000+524288)>>20;
    s->temp_dC=(int16_t)((t*2000+524288)>>20)-500;
    s->valid |= CLIMATE;
    return true;
}
void decode_ap3216(Sample *s, const uint8_t f[4])
{
    s->lux=(uint16_t)((35U*(f[0]|(f[1]<<8))+50)/100);
    s->valid |= LIGHT;
    s->valid &= ~PROXIMITY;
    if (!((f[2]|f[3])&0x40)) {
        s->proximity=((f[3]&63)<<4)|(f[2]&15);
        s->valid |= PROXIMITY;
    }
}
static int16_t axis(const uint8_t *p, int scale, int divisor)
{
    return (int16_t)((int32_t)(int16_t)((p[0]<<8)|p[1])*scale/divisor);
}
void decode_icm(Sample *s, const uint8_t f[14])
{
    s->x_mg=axis(f,1000,16384); s->y_mg=axis(f+2,1000,16384); s->z_mg=axis(f+4,1000,16384);
    s->gx_dps10=axis(f+8,10,131); s->gy_dps10=axis(f+10,10,131); s->gz_dps10=axis(f+12,10,131);
    s->moved=abs(s->x_mg)>500 || abs(s->y_mg)>500 ||
        abs(s->gx_dps10)>300 || abs(s->gy_dps10)>300 || abs(s->gz_dps10)>300;
    s->valid |= MOTION;
}
/* Intentionally narrow JSON grammar: four unique fields, ASCII identifiers,
 * no escapes, bounded strings, integer expiry. Embedded NULs are rejected. */
static void ws(const char **p, const char *end)
{
    while (*p<end && (**p==' ' || **p=='\t' || **p=='\r' || **p=='\n')) ++*p;
}
static bool take(const char **p,const char *e,char c)
{
    ws(p,e); if (*p==e || **p!=c) return false; ++*p; return true;
}
static bool string(const char **p,const char *e,char *out,size_t cap)
{
    if (!take(p,e,'"')) return false;
    size_t n=0;
    while (*p<e && **p!='"') {
        char c=*(*p)++;
        if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-') || n+1>=cap) return false;
        out[n++]=c;
    }
    out[n]=0;
    return n && take(p,e,'"');
}
bool parse_command(const char *data,size_t length,Command *c)
{
    *c=(Command){0};
    if (!data || !length || length>191) return false;
    const char *p=data,*e=data+length;
    unsigned fields=0;
    if (!take(&p,e,'{')) return false;
    for (unsigned i=0;i<4;i++) {
        char key[16],value[33]; unsigned bit;
        if (!string(&p,e,key,sizeof key)||!take(&p,e,':')) return false;
        if (!strcmp(key,"expires_ms")) {
            bit=4; ws(&p,e); uint32_t n=0;
            if (p==e || *p<'0'||*p>'9') return false;
            if (*p=='0' && p+1<e && p[1]>='0' && p[1]<='9') return false;
            while (p<e && *p>='0' && *p<='9') {
                unsigned d=(unsigned)(*p++-'0');
                if (n>(UINT32_MAX-d)/10) return false;
                n=n*10+d;
            }
            c->expires_ms=n;
        } else {
            if (!string(&p,e,value,sizeof value)) return false;
            if (!strcmp(key,"command_id")) {bit=1; strcpy(c->id,value);}
            else if (!strcmp(key,"boot_id")) {
                bit=2; if (strlen(value)!=16) return false; strcpy(c->boot,value);
            } else if (!strcmp(key,"state")) {
                bit=8; if (strcmp(value,"ON")&&strcmp(value,"OFF")) return false;
                c->on=!strcmp(value,"ON");
            } else return false;
        }
        if (fields&bit) return false;
        fields|=bit;
        if (!take(&p,e,i==3?'}':',')) return false;
    }
    ws(&p,e);
    return fields==15 && p==e;
}
bool command_fresh(const Command *c,const char *boot,uint32_t now)
{
    int32_t remaining=(int32_t)(c->expires_ms-now);
    return !strcmp(c->boot,boot) && remaining>0 && remaining<=10000;
}
