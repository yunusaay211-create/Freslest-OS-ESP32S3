int main(){
    assert(fmui::prepareAtlas());
    using boost::Mode;using boost::Work;
    assert(boost::decode(5)==Mode::Automatic&&boost::busyPercent(250000,1000000)==75);
    assert(boost::busyPercent(3000000,1000000)==-1);
    boost::Policy policy;
    assert(policy.update(Mode::Automatic,Work::Idle,15,0,false)==Mode::Balanced);
    assert(policy.update(Mode::Automatic,Work::Idle,15,11999,false)==Mode::Balanced);
    assert(policy.update(Mode::Automatic,Work::Idle,15,12000,false)==Mode::Eco);
    assert(policy.update(Mode::Automatic,Work::Idle,30,13000,false)==Mode::Eco);
    assert(policy.update(Mode::Automatic,Work::App,90,20000,false)==Mode::Eco);
    assert(policy.update(Mode::Automatic,Work::App,90,24000,false)==Mode::Performance);
    assert(policy.update(Mode::Automatic,Work::Game,5,24001,false)==Mode::Game);
    assert(policy.update(Mode::Automatic,Work::Idle,5,24002,false)==Mode::Balanced);
    assert(policy.update(Mode::Game,Work::Game,70,24003,true)==Mode::Balanced);
    assert((boost::Pool{100,60,30,10}.fragmentation()==50));
    assert(boost::Pool{}.fragmentation()==-1);
    window=true;settingsLoad();assert(darkT.bg==0);
    window=false;settingsLoad();assert(darkT.bg==0x08a4);
    window=true;settingsLoad();assert(darkT.bg==0 && lightT.bg==0xffff);
    darkMode=false;assert(settingsSaveChecked());darkMode=true;settingsLoad();assert(!darkMode);
    saveFails=true;assert(!settingsSaveChecked()&&!settingsSaveWifiForSetup("test",""));saveFails=false;
    assert(settingsSaveWifiForSetup("test",""));settingsLoad();assert(wifiEnabled&&wifiSSID=="test"&&wifiPASS.empty());
    nvs["other"]=123;
    nvs["cb_mode"]=255;settingsLoad();assert(boost::selected()==Mode::Automatic&&!writes);
    for(unsigned m=0;m<5;++m){
        assert(settingsSetBoostMode(m));unsigned before=writes;
        assert(settingsSetBoostMode(m)&&writes==before);
        boost::setMode(Mode::Balanced);settingsLoad();assert(unsigned(boost::selected())==m);
    }
    saveFails=true;assert(!settingsSetBoostMode(0)&&boost::selected()==Mode::Automatic&&nvs["other"]==123);saveFails=false;
    failStart=true;boost::begin();assert(!boost::active()&&boost::effective()==Mode::Balanced);
    failStart=false;boost::begin();assert(boost::active()&&entry);
    boost::context(Work::Idle,true);unsigned step=0;
    struct End{};
    onWait=[&](unsigned ms){
        auto s=boost::sample();
        assert(s.stackFree==1736);
        if(step==0){assert(s.cpu[0]==-1&&ms==1000);boost::setMode(Mode::Eco);}
        if(step==1){
            assert(s.cpu[0]==80&&s.cpu[1]==25&&s.serviceUs==90&&s.windowUs==1000000);
            assert(boost::ioCore()==1&&boost::effective()==Mode::Eco);
            boost::applyClock(true);assert(clockMhz==160);boost::applyClock(false);assert(clockMhz==240);
            boost::context(Work::Game,false);boost::setMode(Mode::Automatic);
        }
        if(step==2){assert(ms==4000&&boost::effective()==Mode::Game);internalFree=1000;}
        if(step==3){assert(s.critical&&boost::effective()==Mode::Balanced&&!boost::ioHeadroom(4096));throw End{};}
        ++step;tickUs+=1000000;idleUs[0]+=200000;idleUs[1]+=750000;selfUs+=90;
    };
    try{entry(nullptr);}catch(End&){}
    assert(step==3);
    internalFree=140000;
    auto beforeOpen=managerFreeHeap();
    internalFree-=128;externalFree-=4096;
    managerRecordHeap("Video Player",true,beforeOpen);
    auto beforeClose=managerFreeHeap();
    internalFree+=128;externalFree+=4096;
    managerRecordHeap("Video Player",false,beforeClose);
    assert(lastOpen.bytes.internal==-128 && lastOpen.bytes.external==-4096);
    assert(lastClose.bytes.internal==128 && lastClose.bytes.external==4096);
    for(int width : {320,480}){
        tft.widthPx=width;window=width==480;
        for(int n=0;n<50;++n){
            app=APP_MANAGER;managerEnter();int h=tft.height();
            auto click=[&](int x,int y){usbPointer={x,y*h/320,true,true,true,false,0};managerLoop(millis());usbPointer={};};
            click(12,180);assert(!boost::enabledProfile()&&boost::effective()==Mode::Balanced);
            click(12,180);assert(boost::enabledProfile());
            click(width/2,220);assert(page==Page::RamTest&&allocations==1);
            for(int i=0;i<32;++i)managerLoop(millis());
            assert(allocations==0&&!strcmp(testResult,"All 8192 bytes verified"));
            click(12,290);click(12,220);assert(page==Page::CpuTest);
            managerLoop(millis());click(12,290);assert(page==Page::Dashboard);
            click(width/2+20,255);assert(page==Page::Storage&&volumeCount==5);
            click(20,265);assert(volumeOffset==4);
            click(width-42,50);assert(volume==2&&volumeOffset==0);
            click(width/2+20,290);assert(diagnostics);
            unsigned last=rescans,usbBefore=usbEjects,sdBefore=sdEjects;
            click(18,245);assert(rescans==last+1);
            click(width/2+20,245);assert(usbEjects==usbBefore+1);
            click(width/2,50);assert(volume==1);
            click(width/2+20,245);assert(sdEjects==sdBefore+1 && storageHint);
            click(width/2+20,290);assert(!diagnostics);
            click(12,290);assert(page==Page::Dashboard);
            click(12,254);assert(page==Page::Overview);
            click(12,156);assert(boost::selected()==Mode::Eco);
            click(width/2+12,213);assert(page==Page::Memory);
            click(width/2+12,290);assert(page==Page::History&&!allocations);
            assert(strstr(lines[1],"I-128 P-4096") && strstr(lines[2],"I+128 P+4096"));
            assert(strstr(lines[5],"Pending") && strstr(lines[7],"Pending"));
            click(width/2+12,290);assert(page==Page::Memory);
            click(12,290);assert(page==Page::Overview);
            click(width/2+12,232);assert(page==Page::Tasks&&allocations==1);
            assert(boost::task(0).id==10&&boost::task(2).affinity==-1);
            click(width/2+12,290);assert(allocations==1);
            click(12,290);assert(allocations==0);
            click(12,290);assert(app==APP_TEST_3D);
            managerEnter();click(12,254);click(width/2+12,290);assert(app==APP_TEST_BUTTONS);
            managerExit();assert(allocations==0&&boost::active());
        }
        failAlloc=true;assert(!boost::captureTasks()&&!allocations);failAlloc=false;
        app=APP_TEST_BUTTONS;buttonTesterEnter();buttonTesterLoop(millis());
        assert(previousInputs[4]==0&&previousInputs[11]==2&&previousInputs[15]==2);
        physical=16;input.keyboards=input.mice=1;input.keys[0x29/8]=1u<<(0x29%8);input.mouse_buttons=2;
        buttonTesterLoop(millis());assert(previousInputs[4]==1&&previousInputs[12]==1&&previousInputs[15]==1);
        unsigned before=damageCalls;buttonTesterLoop(millis());assert(before==damageCalls);
        input={};physical=0;bBack.held=true;buttonTesterLoop(10);buttonTesterLoop(709);assert(app==APP_TEST_BUTTONS);
        buttonTesterLoop(710);assert(app==APP_MANAGER);bBack.held=false;
    }
    tft.widthPx=480;test3dEnter();
    for(int i=0;i<6;++i){
        test3dLoop(millis());tickUs+=20000;
        test3dPresented(++presents);
    }
    assert(frames.average10()==500&&frames.shortest==20000&&frames.longest==20000);
    const auto intervals=frames.intervals;test3dPresented(presents);assert(intervals==frames.intervals);
    for(unsigned i=1;i<=4;++i){
        bFire.edge=true;unsigned saved=triangles;
        test3dLoop(millis());assert(level==i%4);
        unsigned count[]={1,2,4,9};assert(triangles-saved==12*count[level]);
        assert(!frames.intervals);
    }
    bFire.edge=false;bOk.held=true;test3dLoop(10000);bOk.held=false;test3dLoop(10700);assert(shape==SHAPE_PYRAMID);
    bBack.edge=true;test3dLoop(10701);assert(test3dWantsExit());test3dExit();
    boost::published.heap={100000,50000,25000,10000};
    switchPage(Page::Memory);assert(!strcmp(lines[0],"INTERNAL RAM")&&lines[10][0]);
    tickUs+=23000000;assert(!boost::healthy(millis())&&boost::effective()==Mode::Balanced);
    memory();assert(!strcmp(lines[0],"Telemetry unavailable")&&!lines[10][0]);
    unsigned before=damageCalls;memory();assert(damageCalls==before);
    // Deterministic simulated uptime, without a Manager window or new tasks.
    boost::Sample reading{};
    reading.internal={160*1024,120*1024,88*1024,31*1024};
    for(unsigned i=0;i<boost::checkpointCount;++i){
        uint64_t target=uint64_t(boost::checkpointHours[i])*3600000000ULL;
        boost::checkpoint(target-1,reading);
        assert(!boost::memoryCheckpoint(i).minute);
        externalFree=(6000-i)*1024;
        boost::checkpoint(target+2000000,reading);
        auto saved=boost::memoryCheckpoint(i);
        assert(saved.minute==boost::checkpointHours[i]*60 && saved.internalKiB.free==120);
        assert(saved.internalKiB.minimum==31 && saved.internalKiB.largest==88);
        assert(saved.externalKiB.free==6000-i && saved.externalKiB.largest==(6000-i)/2);
        tickUs=target+2000000;
        switchPage(Page::History);
        assert(!strstr(lines[5+i],"Pending") && strstr(lines[5+i],"120/"));
    }
    assert(!allocations && !boost::memoryCheckpoint(3).minute && boost::memoryCheckpoint(0).externalKiB.free==6000);
    puts("PASS: simulated 1/6/24 hour samples, signed opening/closing deltas, RAM Monitor on both layouts");
    puts("PASS: service startup/failure, real interval arithmetic with deterministic counters, profiles/hysteresis, clock guards, NVS restart and write failure, task/heap pressure, 100 Manager open/close cycles, both layouts, HID release, all four 3D loads and accepted-frame timing.");
}
