#include "model.h"
#include <string.h>
#define CHECK(x) do { if (!(x)) return __LINE__; } while(0)
int run_tests(void)
{
    Command c;
    const char good[]="{\"command_id\":\"test-1\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":5000,\"state\":\"ON\"}";
    CHECK(parse_command(good,strlen(good),&c));
    CHECK(c.on && c.expires_ms==5000);
    CHECK(command_fresh(&c,"0123456789abcdef",1000));
    CHECK(!command_fresh(&c,"ffffffffffffffff",1000));
    CHECK(!command_fresh(&c,"0123456789abcdef",5000));
    c.expires_ms=20;CHECK(command_fresh(&c,"0123456789abcdef",0xfffffff0));
    const char *bad[]={
        "{}", "[]", "null", "{\"command_id\":\"x\"}",
        "{\"command_id\":\"x\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":-1,\"state\":\"ON\"}",
        "{\"command_id\":\"x\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":4294967296,\"state\":\"ON\"}",
        "{\"command_id\":\"x\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":01,\"state\":\"ON\"}",
        "{\"command_id\":\"x\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":1000,\"state\":\"TOGGLE\"}",
        "{\"command_id\":\"x\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":1000,\"state\":\"ON\"}garbage",
        "{\"command_id\":\"x\",\"boot_id\":\"0123456789abcdef\",\"expires_ms\":1000,\"expires_ms\":1000}"
    };
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) CHECK(!parse_command(bad[i],strlen(bad[i]),&c));
    char embedded[sizeof good];memcpy(embedded,good,sizeof good);embedded[15]=0;
    CHECK(!parse_command(embedded,sizeof embedded-1,&c));
    for(unsigned n=0;n<strlen(good);n++) CHECK(!parse_command(good,n,&c));
    Sample s={0};uint8_t aht[]={0x08,0x80,0,0x06,0,0,0};
    CHECK(decode_aht(&s,aht,false));CHECK(s.humidity_dPct==500 && s.temp_dC==250);
    CHECK(!decode_aht(&s,aht,true));CHECK(!(s.valid&CLIMATE));
    aht[0]=0x88;CHECK(!decode_aht(&s,aht,false));
    uint8_t ap[]={100,0,0x0f,0x3f};decode_ap3216(&s,ap);
    CHECK(s.lux==35 && s.proximity==1023 && (s.valid&PROXIMITY));
    ap[2]|=0x40;decode_ap3216(&s,ap);CHECK(!(s.valid&PROXIMITY));
    uint8_t axes[14]={0};axes[4]=0x40;axes[8]=0x33;axes[9]=0x2c;
    decode_icm(&s,axes);CHECK(s.z_mg==1000 && s.gx_dps10==1000 && s.moved);
    axes[8]=axes[9]=0;decode_icm(&s,axes);CHECK(!s.moved);
    return 0;
}
