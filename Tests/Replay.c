// Replay fan/temperature channels from a text SMC capture into an in-memory bus.
// Never opens IOKit. Input is filtered so serial numbers etc. are not processed.
#define KZ_FAKE_CAPACITY 2048
#include "Fake.h"

static bool useful(uint32_t key) {
    if ((key>>24)=='T') return true;
    if (key==KZ_FNUM || key==KZ_MASK || key==KZ_TEST) return true;
    if ((key>>16)<0x4630 || (key>>16)>0x4639) return false;
    unsigned suffix=key&65535;
    return suffix==('M'<<8|'d') || suffix==('m'<<8|'d') || suffix==('T'<<8|'g') ||
        suffix==('M'<<8|'n') || suffix==('M'<<8|'x') || suffix==('A'<<8|'c');
}
int main(int argc,char **argv) {
    for (int i=1;i<argc;i++) {
        FILE *in=fopen(argv[i],"r");
        CHECK(in);
        char line[512];
        Fake hw={0};
        while(fgets(line,sizeof(line),in)) {
            char name[4],hex[65];
            unsigned type,len,attributes;
            if (sscanf(line,"[%4c] type [%*4c] %x len [ %u] attr [%x] -> %64[0-9A-Fa-f]",
                    name,&type,&len,&attributes,hex)!=5) continue;
            uint32_t key=KZ_KEY(name[0],name[1],name[2],name[3]);
            if (!useful(key) || !len || len>32 || strlen(hex)!=len*2) continue;
            KzValue v={.type=type,.size=len};
            for (unsigned j=0;j<len;j++) CHECK(sscanf(&hex[j*2],"%2hhx",&v.bytes[j])==1);
            put(&hw,key,v);
        }
        fclose(in);
        KzControl c={.bus={&hw,read_fake,write_fake,thermal_fake,pause_fake,false}};
        KzSnapshot s;
        KzError result=kz_scan(&c.bus,&s);
        const char *basename=strrchr(argv[i],'/');
        printf("%-22s %2d fan(s) %3d C  %-10s",basename?basename+1:argv[i],s.count,s.hottest,kz_error_key(result));
        if (s.count) printf(" %d..%d",s.fans[0].minimum,s.fans[0].maximum);
        Fake capture=hw;
        if (!result) {
            int goals[KZ_MAX_FANS]={0};
            for (int j=0;j<s.count;j++) goals[j]=(s.fans[j].minimum+s.fans[j].maximum)/2;
            CHECK(kz_set(&c,goals,s.count)==KZ_OK);
            for (int j=0;j<s.count;j++) {
                const KzFan *fan=&s.fans[j];
                if (s.hottest>=KZ_FULL_C) CHECK(c.goals[j]==fan->maximum);
                if (s.hottest>=KZ_RAISE_C && c.goals[j]<fan->maximum)
                    CHECK(c.goals[j]>=fan->rpm && c.goals[j]>=fan->target);
            }
            CHECK(kz_restore(&c));
        }
        hw=capture;
        c=(KzControl){.bus={&hw,read_fake,write_fake,thermal_fake,pause_fake,false}};
        hw.mirror=true;
        KzError probe=kz_start_probe(&c);
        printf("  probe %s",kz_error_key(probe));
        if (probe==KZ_OK) {
            CHECK(s.hottest>0 && s.hottest<KZ_PROBE_LIMIT_C);
            CHECK(kz_check(&c,true)==KZ_OK);
            for (int j=0;j<s.count;j++) {
                CHECK(c.goals[j]>=s.fans[j].rpm+500 && c.goals[j]<=s.fans[j].maximum);
            }
            CHECK(kz_restore(&c));
        } else CHECK(!hw.writes && !kz_claimed(&c));
        puts("");
    }
}
