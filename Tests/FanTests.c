#include "Fake.h"
#include <limits.h>

static const int pair[] = {2900,3300};
static void encoding(void) {
    for (int rpm=0; rpm<=KZ_MAX_RPM; rpm++) {
        KzValue a=fixed(rpm), b=real((float)rpm);
        CHECK(kz_decode_rpm(&a)==rpm && kz_decode_rpm(&b)==rpm);
        if (rpm) {
            KzValue u=fixed(0),v=real(0);
            CHECK(kz_encode_rpm(&u,rpm) && kz_encode_rpm(&v,rpm));
            CHECK(!memcmp(&u,&a,sizeof(a)) && !memcmp(&v,&b,sizeof(b)));
        }
    }
    KzValue v=real(NAN);
    CHECK(kz_decode_rpm(&v)==-1 && kz_temperature(&v)==-1);
    v=real(INFINITY); CHECK(kz_decode_rpm(&v)==-1);
    v=real(-100); CHECK(kz_decode_rpm(&v)==-1);
    v=real(20000); CHECK(kz_decode_rpm(&v)==-1);
    v.size=2; CHECK(kz_decode_rpm(&v)==-1 && !kz_encode_rpm(&v,1400));
    v=fixed(1234); CHECK(!kz_encode_rpm(&v,0) && !kz_encode_rpm(&v,16384));
    v=word(1210); CHECK(kz_decode_rpm(&v)==1210 && !kz_encode_rpm(&v,1210));
    v=word(42); CHECK(kz_temperature(&v)==-1);
    v=word(82*256+128); v.type=KZ_SP78; CHECK(kz_temperature(&v)==83);
    v.bytes[0]=255; CHECK(kz_temperature(&v)==-1);
    CHECK(!kz_fan_key(-1,'M','d') && !kz_fan_key(10,'M','d'));
    CHECK(kz_fan_key(9,'M','d')==KZ_KEY('F','9','M','d'));
    CHECK(!strcmp(kz_error_key((KzError)-1),"unconfirmed"));
}

static void noWrite(void) {
    Fake m; KzControl c = fake_open(&m,true,0);
    CHECK(kz_set(&c,pair,2)==KZ_FANLESS && !m.writes);
    c = fake_open(&m,true,11);
    CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY && !m.writes);
    c = fake_open(&m,true,2);
    m.missing=KZ_FNUM; CHECK(kz_set(&c,pair,2)==KZ_OFFLINE);
    m.missing=kz_fan_key(0,'T','g'); CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY);
    m.missing=kz_fan_key(1,'M','x'); CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY);
    m.missing=kz_fan_key(1,'A','c'); CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY);
    m.missing=0; put(&m,kz_fan_key(1,'T','g'),word(1400));
    CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY && !m.writes);
    c = fake_open(&m,true,2);
    put(&m,KZ_TEST,byte(1)); CHECK(kz_set(&c,pair,2)==KZ_IN_USE);
    put(&m,KZ_TEST,byte(0)); put(&m,kz_fan_key(1,'m','d'),byte(1));
    CHECK(kz_set(&c,pair,2)==KZ_IN_USE && !m.writes);
    c = fake_open(&m,false,2);
    put(&m,KZ_MASK,word(1)); CHECK(kz_set(&c,pair,2)==KZ_IN_USE);
    put(&m,KZ_MASK,word(0));
    CHECK(kz_set(&c,pair,0)==KZ_INVALID && kz_set(&c,pair,3)==KZ_INVALID);
    CHECK(kz_set(&c,NULL,2)==KZ_INVALID);
    int bad[] = {INT_MIN,0,1199,6010,INT_MAX};
    for (size_t i=0;i<sizeof(bad)/sizeof(*bad);++i)
        CHECK(kz_set(&c,(int[]){1300,bad[i]},2)==KZ_INVALID);
    m.pressure=3; CHECK(kz_set(&c,pair,2)==KZ_HOT);
    m.pressure=0; put(&m,TEMP_KEY,real(128)); CHECK(kz_set(&c,pair,2)==KZ_SENSOR);
    m.missing=TEMP_KEY; m.pressure=-1; CHECK(kz_set(&c,pair,2)==KZ_SENSOR);
    CHECK(!m.writes);
}

static void intel(void) {
    Fake m;
    for (unsigned mask=0; mask<65536; mask+=4) {
        KzControl c = fake_open(&m,false,2);
        put(&m,KZ_MASK,word((int)mask));
        CHECK(kz_set(&c,pair,2)==KZ_OK && c.active);
        KzValue *v=look(&m,KZ_MASK);
        CHECK((unsigned)(v->bytes[0]*256+v->bytes[1])==mask+3);
        CHECK(kz_restore(&c) && !kz_claimed(&c));
        CHECK((unsigned)(v->bytes[0]*256+v->bytes[1])==mask);
    }
    for (int i=0;i<2;i++) {
        KzControl legacy=fake_open(&m,false,2);
        m.missing=kz_fan_key(i,'M','d');
        put(&m,KZ_MASK,word(1<<i));
        KzSnapshot s;
        CHECK(kz_scan(&legacy.bus,&s)==KZ_IN_USE && !s.fans[i].modeKey &&
              s.fans[i].mode==1 && s.fans[1-i].mode==0);
        put(&m,KZ_MASK,word(0));
        CHECK(kz_scan(&legacy.bus,&s)==KZ_OK && !s.fans[i].mode);
    }
    KzControl c=fake_open(&m,false,1);
    m.missing=kz_fan_key(0,'M','d');
    CHECK(kz_set(&c,pair,1)==KZ_OK && kz_restore(&c));
    m.missing=KZ_MASK;
    CHECK(kz_set(&c,pair,1)==KZ_OK && kz_restore(&c));
}

static void silicon(void) {
    Fake m; KzControl c=fake_open(&m,true,2);
    m.requireTest=true; m.rejectUntil=3000;
    CHECK(kz_set(&c,pair,2)==KZ_OK && m.delayTotal==3000);
    CHECK(look(&m,KZ_TEST)->bytes[0]==1);
    CHECK(kz_check(&c,false)==KZ_OK && kz_check(&c,true)==KZ_STALLED);
    put(&m,kz_fan_key(0,'A','c'),real(2900));
    put(&m,kz_fan_key(1,'A','c'),real(3350));
    CHECK(kz_check(&c,true)==KZ_OK);
    CHECK(kz_set(&c,(int[]){1500,4200},2)==KZ_OK);
    CHECK(kz_restore(&c) && !look(&m,KZ_TEST)->bytes[0]);
    c=fake_open(&m,true,1);
    m.missing=KZ_TEST;
    CHECK(kz_set(&c,pair,1)==KZ_OK && kz_restore(&c));
    m.missing=kz_fan_key(0,'m','d'); put(&m,kz_fan_key(0,'M','d'),byte(3));
    CHECK(kz_set(&c,pair,1)==KZ_OK && kz_restore(&c));
    CHECK(look(&m,kz_fan_key(0,'M','d'))->bytes[0]==0);
    c=fake_open(&m,true,1); m.requireTest=true; m.cancel=true;
    CHECK(kz_set(&c,pair,1)==KZ_CANCELLED && !kz_claimed(&c));
    c=fake_open(&m,true,1); m.requireTest=true; m.hotDuringRequest=true;
    CHECK(kz_set(&c,pair,1)==KZ_HOT && !kz_claimed(&c));
}

static void failures(void) {
    Fake m; KzControl c;
    for (int arm=0;arm<2;arm++) {
        for (int i=0;i<2;i++) {
            c=fake_open(&m,arm,2);
            m.deny=kz_fan_key(i,'T','g');
            CHECK(kz_set(&c,pair,2)==KZ_WRITE && !kz_claimed(&c));
            CHECK(!look(&m,kz_fan_key(0,arm?'m':'M','d'))->bytes[0]);
            CHECK(!look(&m,kz_fan_key(1,arm?'m':'M','d'))->bytes[0]);
            c=fake_open(&m,arm,2); m.altered=kz_fan_key(i,'T','g');
            CHECK(kz_set(&c,pair,2)==KZ_VERIFY && !kz_claimed(&c));
        }
        c=fake_open(&m,arm,2); m.shadow=true; m.deny=kz_fan_key(0,arm?'m':'M','d');
        // No release ACK: clear readings alone cannot prove that there are
        // no manual requests left in the firmware queue.
        CHECK(kz_set(&c,pair,2)==KZ_RESTORE && kz_claimed(&c));
        m.deny=0;
        CHECK(kz_restore(&c) && !kz_claimed(&c));
        c=fake_open(&m,arm,2); m.mirror=true;
        CHECK(kz_set(&c,pair,2)==KZ_OK && kz_check(&c,true)==KZ_OK);
        m.ioError=TEMP_KEY; CHECK(kz_check(&c,true)==KZ_SENSOR);
        m.ioError=kz_fan_key(0,'A','c'); CHECK(kz_check(&c,true)==KZ_SENSOR);
        m.ioError=0; m.pressure=3; CHECK(kz_check(&c,true)==KZ_HOT);
        m.pressure=0; put(&m,kz_fan_key(1,'T','g'),real(3000));
        CHECK(kz_check(&c,false)==KZ_VERIFY);
        m.failRestore=true; CHECK(!kz_restore(&c) && kz_claimed(&c));
        CHECK(kz_set(&c,pair,2)==KZ_RESTORE);
        m.failRestore=false; CHECK(kz_restore(&c) && !kz_claimed(&c));
    }
}

static bool hotter_after_mode(void *ctx, uint32_t key, const KzValue *v) {
    bool ok=write_fake(ctx,key,v);
    if ((key&255)=='d' && v->bytes[0]) put(ctx,TEMP_KEY,real(65));
    return ok;
}

static bool heat_during_wait(void *ctx,unsigned ms,bool restoring) {
    if (ms && !restoring) put(ctx,TEMP_KEY,real(65));
    return pause_fake(ctx,ms,restoring);
}

static void adaptive_limits(void) {
    Fake m; KzControl c;
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) {
        c=fake_open(&m,arm,n);
        put(&m,kz_fan_key(n-1,'A','c'),real(5900));
        CHECK(kz_start_probe(&c)==KZ_HEADROOM && !m.writes);
        c=fake_open(&m,arm,n);
        m.pressure=1; CHECK(kz_start_probe(&c)==KZ_HOT && !m.writes);
        c=fake_open(&m,arm,n);
        m.missing=TEMP_KEY; CHECK(kz_start_probe(&c)==KZ_SENSOR && !m.writes);
        c=fake_open(&m,arm,n);
        c.bus.write=hotter_after_mode;
        CHECK(kz_start_probe(&c)==KZ_HOT && !kz_claimed(&c));
        CHECK(kz_decode_rpm(look(&m,kz_fan_key(0,'T','g')))==(arm?0:1400));
        c=fake_open(&m,arm,n);
        m.altered=kz_fan_key(0,'T','g');c.bus.delay=heat_during_wait;
        CHECK(kz_start_probe(&c)==KZ_HOT && !kz_claimed(&c));
        c=fake_open(&m,arm,n);
        c.intent=KZ_SMART_CONTROL;
        m.missing=TEMP_KEY;CHECK(kz_set(&c,pair,n)==KZ_SENSOR && !m.writes);
        m.missing=0; m.mirror=true;
        put(&m,kz_fan_key(0,'A','c'),real(5500));
        CHECK(kz_set(&c,pair,n)==KZ_OK && c.goals[0]==5500);
        CHECK(kz_restore(&c));
    }
    // Settling on fan 1 must not hide lost telemetry or mode ownership on fan 2.
    c=fake_open(&m,true,2);
    CHECK(kz_set(&c,pair,2)==KZ_OK);
    m.missing=kz_fan_key(1,'A','c');
    CHECK(kz_check(&c,true)==KZ_SENSOR);
    m.missing=0;
    put(&m,kz_fan_key(1,'m','d'),byte(0));
    CHECK(kz_check(&c,true)==KZ_VERIFY);
    CHECK(kz_restore(&c));
    c=fake_open(&m,false,2);
    m.missing=TEMP_KEY;
    CHECK(kz_set(&c,pair,2)==KZ_SENSOR && !m.writes);
    puts("PASS fresh thermal checks: re-read before writes, heat during waits, probe headroom and smart floor");
}

static const uint32_t secondTemp=KZ_KEY('T','G','0','D');

static bool limit_after_claim(void *ctx,uint32_t key,const KzValue *value) {
    bool ok=write_fake(ctx,key,value);
    if ((key&255)=='d' && value->bytes[0])
        put(ctx,kz_fan_key(0,'M','x'),real(2700));
    return ok;
}

static bool lost_after_claim(void *ctx,uint32_t key,const KzValue *value) {
    bool ok=write_fake(ctx,key,value);
    if ((key&255)=='d' && value->bytes[0]) ((Fake*)ctx)->missing=secondTemp;
    return ok;
}

static bool interrupted_restore(void *ctx,unsigned ms,bool restoring) {
    return !restoring && pause_fake(ctx,ms,false);
}

static void safety_changes(void) {
    Fake m; KzControl c;
    for (int arm=0;arm<2;arm++) for (int count=1;count<=2;count++) {
        c=fake_open(&m,arm,count);
        m.mirror=true;
        put(&m,secondTemp,real(81));
        CHECK(kz_set(&c,pair,count)==KZ_OK);
        // A cool CPU must not hide the sudden loss of a hot GPU.
        m.missing=secondTemp;
        CHECK(kz_check(&c,true)==KZ_SENSOR);
        m.missing=0;
        put(&m,secondTemp,real(NAN));
        CHECK(kz_check(&c,true)==KZ_SENSOR);
        CHECK(kz_restore(&c));
        // The next takeover can establish a different set of valid sensors.
        CHECK(kz_set(&c,pair,count)==KZ_OK);
        put(&m,secondTemp,real(78));
        CHECK(kz_check(&c,true)==KZ_OK);
        m.ioError=secondTemp;
        CHECK(kz_set(&c,pair,count)==KZ_SENSOR && !kz_claimed(&c));
        c=fake_open(&m,arm,count);
        put(&m,secondTemp,real(57));
        c.bus.write=lost_after_claim;
        CHECK(kz_start_probe(&c)==KZ_SENSOR && !kz_claimed(&c));
        CHECK(kz_decode_rpm(look(&m,kz_fan_key(0,'T','g')))==(arm?0:1400));

        c=fake_open(&m,arm,count);
        c.bus.write=limit_after_claim;
        CHECK(kz_set(&c,pair,count)==KZ_VERIFY && !kz_claimed(&c));
        CHECK(kz_decode_rpm(look(&m,kz_fan_key(0,'T','g')))==(arm?0:1400));
        c=fake_open(&m,arm,count);m.mirror=true;
        CHECK(kz_set(&c,pair,count)==KZ_OK);
        uint32_t maximum=kz_fan_key(count-1,'M','x');
        m.missing=maximum;
        CHECK(kz_check(&c,true)==KZ_SENSOR);
        m.missing=0;
        put(&m,maximum,arm?real(2400):fixed(2400));
        CHECK(kz_set(&c,pair,count)==KZ_VERIFY && !kz_claimed(&c));
        c=fake_open(&m,arm,count);
        CHECK(kz_set(&c,pair,count)==KZ_OK);
        m.missing=KZ_FNUM;
        CHECK(!kz_restore(&c) && kz_claimed(&c));
        m.missing=0;
        put(&m,KZ_FNUM,byte(count+1));
        CHECK(!kz_restore(&c) && kz_claimed(&c));
        put(&m,KZ_FNUM,byte(count));
        c.bus.delay=interrupted_restore;
        CHECK(!kz_restore(&c) && kz_claimed(&c));
        c.bus.delay=pause_fake;
        CHECK(kz_restore(&c) && !kz_claimed(&c));
    }
    c=fake_open(&m,true,2);
    m.ioError=KZ_TEST;
    CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY && !m.writes);
    m.ioError=0;
    put(&m,KZ_TEST,word(0));
    CHECK(kz_set(&c,pair,2)==KZ_READ_ONLY && !m.writes);
    c=fake_open(&m,true,2);
    CHECK(kz_set(&c,pair,2)==KZ_OK);
    put(&m,KZ_TEST,byte(1)); // Another process owns this global flag.
    CHECK(kz_check(&c,false)==KZ_VERIFY);
    CHECK(!kz_restore(&c) && look(&m,KZ_TEST)->bytes[0]==1);
    put(&m,KZ_TEST,byte(0)); CHECK(kz_restore(&c));
    puts("PASS changing hardware: partial sensor loss, updated limits, ownership and verified recovery");
}

static void idle_hardware(void) {
    Fake m;
    int trials=0;
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) {
        for (int kind=0;kind<6;kind++) {
            // Provide valid alternative readings: the second scan is valid
            // on its own but different from the hardware originally armed.
            KzControl c=fake_open(&m,arm,2);
            put(&m,KZ_FNUM,byte(n));
            CHECK(kz_preflight(&c)==KZ_OK && c.initial.count==n && !kz_claimed(&c));
            switch (kind) {
                case 0: put(&m,KZ_FNUM,byte(3-n)); break;
                case 1: put(&m,kz_fan_key(n-1,'M','n'),arm?real(1800):fixed(1800)); break;
                case 2: put(&m,kz_fan_key(n-1,'M','x'),arm?real(4500):fixed(4500)); break;
                case 3: put(&m,kz_fan_key(n-1,'T','g'),arm?fixed(1400):real(1400)); break;
                case 4: m.missing=arm?KZ_TEST:KZ_MASK; break;
                case 5:
                    m.missing=kz_fan_key(n-1,arm?'m':'M','d');
                    if (arm) put(&m,kz_fan_key(n-1,'M','d'),byte(3));
                    break;
            }
            KzSnapshot changed;
            CHECK(kz_scan(&c.bus,&changed)==KZ_OK);
            CHECK(kz_set(&c,pair,n)==KZ_VERIFY && !m.writes && !kz_claimed(&c));
            trials++;
        }
        KzControl c=fake_open(&m,arm,n);
        c.intent=KZ_SMART_CONTROL;
        CHECK(kz_preflight(&c)==KZ_OK);
        put(&m,kz_fan_key(0,'T','g'),arm?real(4200):fixed(4200));
        CHECK(kz_set(&c,pair,n)==KZ_OK && c.goals[0]==4200);
        CHECK(kz_preflight(&c)==KZ_IN_USE);
        CHECK(kz_restore(&c));
    }
    printf("PASS idle hardware: %d changes rejected, 4 updated system floors retained\n",trials);
}

// Change hardware *after* mode acquisition to exercise the final boundary.
static bool newer_demand(void *ctx,uint32_t key,const KzValue *v) {
    bool ok=write_fake(ctx,key,v);
    if ((key&255)=='d' && v->bytes[0]) {
        put(ctx,kz_fan_key(0,'A','c'),real(4950));
        KzValue *demand=look(ctx,kz_fan_key(0,'T','g'));
        CHECK(kz_encode_rpm(demand,5250));
    }
    return ok;
}

static bool hot_after_first(void *ctx,uint32_t key,const KzValue *v) {
    bool ok=write_fake(ctx,key,v);
    if (key==kz_fan_key(0,'T','g')) put(ctx,TEMP_KEY,real(91));
    return ok;
}

static bool pressure_after_second(void *ctx,uint32_t key,const KzValue *v) {
    bool ok=write_fake(ctx,key,v);
    if (key==kz_fan_key(1,'T','g')) ((Fake *)ctx)->pressure=2;
    return ok;
}

static void high_cooling(void) {
    CHECK(kz_cooling(84,1)==KZ_NORMAL && kz_cooling(85,0)==KZ_RAISE_ONLY);
    CHECK(kz_cooling(94,1)==KZ_RAISE_ONLY && kz_cooling(95,0)==KZ_FULL_ONLY);
    CHECK(kz_cooling(49,2)==KZ_FULL_ONLY);
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) {
        Fake m;
        KzControl c=fake_open(&m,arm,n);
        m.mirror=true;
        put(&m,TEMP_KEY,real(91));
        for (int i=0;i<n;i++) {
            int actual=i?5111:4737;
            put(&m,kz_fan_key(i,'A','c'),arm?real(actual):fixed(actual));
            put(&m,kz_fan_key(i,'T','g'),arm?real(actual):fixed(actual));
            put(&m,kz_fan_key(i,'M','n'),arm?real(2317):fixed(2317));
            put(&m,kz_fan_key(i,'M','x'),arm?real(7826):fixed(7826));
        }
        KzSnapshot s;
        CHECK(kz_scan(&c.bus,&s)==KZ_OK && s.hottest==91 && !m.writes);
        CHECK(kz_set(&c,(int[]){4500,4500},n)==KZ_OK);
        CHECK(c.goals[0]==4737 && (n==1 || c.goals[1]==5111));
        CHECK(kz_set(&c,(int[]){6000,6500},n)==KZ_OK && kz_check(&c,true)==KZ_OK);
        CHECK(c.goals[0]==6000 && (n==1 || c.goals[1]==6500));
        int writes=m.writes;
        CHECK(kz_set(&c,(int[]){4500,5500},n)==KZ_OK && m.writes==writes);
        CHECK(c.goals[0]==6000 && (n==1 || c.goals[1]==6500));
        for (int i=0;i<n;i++)
            put(&m,kz_fan_key(i,'A','c'),real((float)c.goals[i]+32));
        CHECK(kz_set(&c,(int[]){6050,6500},n)==KZ_OK && m.writes==writes+1);
        CHECK(c.goals[0]==6050 && (n==1 || c.goals[1]==6500));
        CHECK(kz_set(&c,(int[]){7826,7826},n)==KZ_OK && kz_check(&c,true)==KZ_OK);
        CHECK(c.goals[0]==7826 && (n==1 || c.goals[1]==7826));
        CHECK(kz_restore(&c));
        CHECK(kz_start_probe(&c)==KZ_HOT && !kz_claimed(&c));
        c=fake_open(&m,arm,n);
        put(&m,TEMP_KEY,real(91));
        c.bus.write=newer_demand;
        CHECK(kz_set(&c,pair,n)==KZ_OK && c.goals[0]==5250);
        CHECK(kz_restore(&c));

        // The second fan can have a different hardware maximum.
        for (int mode=0;mode<5;mode++) {
            c=fake_open(&m,arm,n);
            m.mirror=true;
            if (mode==0) put(&m,TEMP_KEY,real(95));
            if (mode==1) m.pressure=2;
            if (mode==2) { put(&m,TEMP_KEY,real(91));c.intent=KZ_SMART_CONTROL; }
            if (mode==3) c.bus.write=hot_after_first;
            if (mode==4) {
                put(&m,TEMP_KEY,real(91));
                if (n==2) c.bus.write=pressure_after_second;
                else m.pressure=2;
            }
            CHECK(kz_set(&c,pair,n)==KZ_OK && kz_check(&c,true)==KZ_OK);
            for (int i=0;i<n;i++) CHECK(c.goals[i]==(arm?6100:6000)+i);
            m.pressure=3;
            CHECK(kz_set(&c,pair,n)==KZ_HOT && !c.active && !kz_claimed(&c));
        }
    }
    puts("PASS hot cooling: 91 C, 4737/5111 to 6000/6500 and 7826, live floor, mixed maxima, late escalation, critical recovery");
}

int main(void) {
    high_cooling();
    idle_hardware();
    safety_changes();
    adaptive_limits();
    encoding(); noWrite(); intel(); silicon(); failures();
    puts("PASS core: 16,384 RPM encodings, 16,384 masks, Intel + Apple Silicon, bounds and rollback");
}
