// The weather app: every state, the ball, and the button by the clock.
static std::string forecastMessage(int64_t at,int code,int hours=26) {
    std::string h,d; static const int hourCodes[]={801,802,500,501,211,803,800,800},dayCodes[]={501,211,803,800,801,741,600,500};
    for(int i=0;i<hours;++i) h+=(i?",[":"[")+std::to_string(at-at%3600+i*3600)+","+std::to_string(24+(i<4?i:4-i/3))+","+std::to_string(i?hourCodes[i%8]:code)+","+std::to_string(i*17%100)+"]";
    const int64_t noon=1798470000; // 2026-12-28 12:00 at UTC-3
    for(int i=0;i<8;++i) d+=(i?",[":"[")+std::to_string(noon+i*86400)+","+std::to_string(29-i%4*2)+","+std::to_string(19-i%3*3)+","+std::to_string(dayCodes[i])+","+std::to_string(i*37%101)+","+std::to_string(noon-24000+i*86400)+","+std::to_string(noon+25000+i*86400)+",9]";
    return "{\"t\":\"forecast\",\"at\":"+std::to_string(at)+",\"loc\":\"Cidade de Exemplo\",\"temp\":24,\"feels\":26,\"code\":"+std::to_string(code)+",\"hum\":78,\"wind\":12,\"dir\":135,\"hours\":["+h+"],\"days\":["+d+"]}";
}
static lv_obj_t *findLabel(lv_obj_t *root,const char *text) {
    if(lv_obj_check_type(root,&lv_label_class)&&!strcmp(lv_label_get_text(root),text)) return root;
    for(uint32_t i=0;i<lv_obj_get_child_cnt(root);++i) if(auto *found=findLabel(lv_obj_get_child(root,i),text)) return found;
    return nullptr;
}
static void weatherTests() {
    Memory memory; Host platform; platform.epoch=1798459200; // 2026-12-28 09:00 at UTC-3
    pda::System system; pda::Shell view; pda::Companion phone;
    lv_obj_clean(lv_scr_act()); lv_obj_clean(lv_layer_top()); shell=&view; systemState=&system;
    system.begin(&memory,&platform,milliseconds); system.state.preferences.timezoneMinutes=-180; system.configure(); phone.begin(system);
    pda::PhoneControl control; phoneHost=PhoneHost(); control.state=[] { return phoneHost.state; }; control.code=[] { return phoneHost.code; }; control.wrongCode=[] { return false; };
    view.setPhone(phone,control); view.begin(true,system); pump(); auto *screen=lv_scr_act();
    require(chatTextPresent(screen,"Clima"),"weather button before any data"); phoneShot("weather-home-empty.ppm");
    launch("clima"); require(!strcmp(title(),"Clima")&&chatTextPresent(screen,"chega pelo celular"),"no phone, no forecast"); phoneShot("weather-empty.ppm");
    phoneHost.state=pda::PhoneState::Connected; phone.connected(milliseconds,80); phoneOutput(phone); pump(400); require(chatTextPresent(screen,"Buscando"),"waiting for the phone");
    phone.receive("{\"t\":\"forecast\",\"why\":\"location\"}"); pump(400); require(chatTextPresent(screen,"onde você está"),"the location is missing on the phone"); phoneShot("weather-location.ppm");
    phone.receive(forecastMessage(platform.epoch,801)); pump(400);
    require(chatTextPresent(screen,"Poucas nuvens")&&chatTextPresent(screen,"Máx 29°   Mín 19°")&&chatTextPresent(screen,"Agora")&&chatTextPresent(screen,"Amanhã"),"now, hours and days"); phoneShot("weather-day.ppm");
    for(int i=0;i<7;++i) input(pda::Action::Move,1,0); phoneShot("weather-hours.ppm");
    for(int i=0;i<4;++i) input(pda::Action::Move,0,1); phoneShot("weather-days.ppm"); for(int i=0;i<12;++i) input(pda::Action::Move,0,1); phoneShot("weather-details.ppm");
    auto *body=lv_obj_get_parent(lv_obj_get_parent(findLabel(screen,"Umidade")));
    const int place=lv_obj_get_scroll_y(body); require(place>0,"the ball moves the page"); phone.receive(forecastMessage(platform.epoch,802)); pump(400);
    require(chatTextPresent(screen,"Parcialmente nublado")&&lv_obj_get_scroll_y(body)==place,"new data keeps the place");
    phoneOutput(phone); type("r"); require(phoneSent(phone,"\"now\":true")&&phone.weatherAsked(),"R asks for a new reading"); pump(400); phoneShot("weather-asking.ppm");
    phone.receive(forecastMessage(platform.epoch,501)); pump(400); for(int i=0;i<16;++i) input(pda::Action::Move,0,-1); phoneShot("weather-rain.ppm");
    phone.receive(forecastMessage(platform.epoch,211)); pump(400); phoneShot("weather-storm.ppm");
    input(pda::Action::Home); require(!lv_obj_get_style_bg_opa(body,0),"the sky stays in the app"); pump(); phoneShot("weather-home.ppm"); require(chatTextPresent(screen,"24°"),"temperature by the clock");
    require(phone.takeForecastChanged(),"kept for the next start"); const std::string kept=phone.forecast().encode();
    // By the ball: up from the first row, the button and the app.
    input(pda::Action::Move,0,-1); input(pda::Action::Move,1,0); for(int i=0;i<2&&!lv_obj_has_state(lv_obj_get_parent(findLabel(screen,"24°")),LV_STATE_FOCUSED);++i) input(pda::Action::Move,-1,0);
    require(lv_obj_has_state(lv_obj_get_parent(findLabel(screen,"24°")),LV_STATE_FOCUSED),"the ball reaches the button"); input(pda::Action::Activate); pump(); require(!strcmp(title(),"Clima"),"the button opens the app"); input(pda::Action::Backspace); pump(); require(strcmp(title(),"Clima"),"back to the home");
    // At night, without the phone, hours later: the hour's temperature takes over.
    phone.disconnected(); phoneHost.state=pda::PhoneState::Waiting; platform.epoch+=13*3600; pump(1100); launch("clima"); pump(400);
    require(chatTextPresent(screen,"desconectado")&&!chatTextPresent(screen,"Sensação"),"an old reading gives way"); phoneShot("weather-night.ppm");
    platform.epoch+=86400*3; pump(1100); pump(400); require(chatTextPresent(screen,"--")&&chatTextPresent(screen,"Hoje"),"days left without hours"); phoneShot("weather-late.ppm");
    platform.epoch+=86400*9; pump(1100); pump(400); require(chatTextPresent(screen,"chega pelo celular"),"nothing left to show");
    pda::Companion next; next.restoreForecast(kept); require(next.forecast().encode()==kept,"restored");
    lv_obj_clean(lv_scr_act()); lv_obj_clean(lv_layer_top());
}
