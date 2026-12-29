// The system update on the screens: asked in the settings, or received in the background.
#include "../../tests/fake_image.h"
struct UpdateSlot : pda::UpdateTarget {
    size_t capacity() override { return 0x300000; }
    bool begin(size_t) override { return true; }
    bool write(const uint8_t *,size_t) override { return true; }
    bool finish() override { return true; }
    void cancel() override {}
};
static void updateTests() {
    Memory memory; Host platform; platform.epoch=1798459200;
    pda::System system; pda::Shell view; pda::Companion phone; pda::Updater updater; UpdateSlot slot;
    lv_obj_clean(lv_scr_act()); lv_obj_clean(lv_layer_top()); shell=&view; systemState=&system;
    system.begin(&memory,&platform,milliseconds); system.configure(); phone.begin(system); updater.begin(slot,"v0.3.0"); phone.setUpdater(updater);
    pda::PhoneControl control; phoneHost=PhoneHost(); control.state=[] { return phoneHost.state; }; control.code=[] { return phoneHost.code; }; control.wrongCode=[] { return false; };
    view.setPhone(phone,control); view.setUpdater(updater); view.begin(true,system); pump();
    auto *top=lv_layer_top(); using State=pda::Updater::State; const std::string image=fakeImage(100000,"v0.4.0");
    auto blocks=[&](size_t from,size_t to) { for(size_t at=from;at<to;at+=2000) { std::string f(1,'\1'); for(int i=0;i<4;++i) f+=char(at>>(8*i)); phone.receive(f+image.substr(at,2000)); } phoneOutput(phone); };
    // In the settings, without the phone.
    launch("ajustes"); require(chatTextPresent(lv_scr_act(),"v0.3.0"),"settings show the version"); phoneShot("settings-update.ppm");
    lv_event_send(findButton(lv_scr_act(),"Atualizar o sistema"),LV_EVENT_CLICKED,nullptr); pump(); require(chatTextPresent(top,"chega pelo celular"),"update without the phone"); phoneShot("update-offline.ppm");
    input(pda::Action::Activate); pump(); require(!lv_obj_get_child_cnt(top)&&!strcmp(title(),"Ajustes"),"closes to the settings");
    // Asked: searching, already the newest, and the whole transfer.
    phoneHost.state=pda::PhoneState::Connected; phone.connected(milliseconds,80); phoneOutput(phone); auto ask=[&] { lv_event_send(findButton(lv_scr_act(),"Atualizar o sistema"),LV_EVENT_CLICKED,nullptr); pump(); };
    ask(); require(updater.state()==State::Asking&&phoneSent(phone,"check"),"asks the phone"); phoneShot("update-asking.ppm");
    phone.receive("{\"t\":\"ota\",\"state\":\"latest\"}"); pump(); require(chatTextPresent(top,"mais nova"),"already the newest"); phoneShot("update-latest.ppm"); input(pda::Action::Home); pump();
    require(updater.state()==State::Idle&&!strcmp(title(),"Ajustes"),"back only closes the window");
    ask(); phone.receive("{\"t\":\"ota\",\"state\":\"cable\"}"); pump(); phoneShot("update-cable.ppm"); input(pda::Action::Activate); pump();
    ask(); phone.receive("{\"t\":\"ota\",\"n\":100000}"); blocks(0,44000); pump(); require(chatTextPresent(top,"44%"),"progress"); phoneShot("update-progress.ppm");
    lv_event_send(findButton(top,"Continuar usando"),LV_EVENT_CLICKED,nullptr); pump(); require(chatTextPresent(top,"44%")&&!chatTextPresent(top,"Recebendo"),"small mark while it goes on"); phoneShot("update-mark.ppm");
    blocks(44000,100000); phone.receive("{\"t\":\"ota\",\"end\":1}"); pump(); require(chatTextPresent(top,"v0.4.0")&&findButton(top,"Reiniciar"),"ready"); phoneShot("update-ready.ppm");
    // It appeared by itself: Enter in the middle of a word must not restart.
    type("abc"); input(pda::Action::Activate,0,0,13); pump(); require(!view.takeRestart()&&!lv_obj_get_child_cnt(top),"the safe choice comes selected"); pump(40000); require(!view.takeRestart()&&!lv_obj_get_child_cnt(top),"later is respected");
    ask(); require(chatTextPresent(top,"v0.4.0"),"the settings offer it again"); input(pda::Action::Activate); pump(); require(view.takeRestart(),"restart");
    // Received with nobody around: restarts by itself, but not over a running timer.
    updater=pda::Updater(); updater.begin(slot,"v0.3.0"); home(); pump(); system.state.timerRunning=true; system.state.timerMs=300000; system.state.timerDeadline=system.utc()+300;
    phone.receive("{\"t\":\"ota\",\"n\":100000}"); blocks(0,100000); phone.receive("{\"t\":\"ota\",\"end\":1}"); pump(35000); require(!view.takeRestart(),"waits for the timer");
    system.state.timerRunning=false; pump(); require(view.takeRestart(),"restarts when idle");
    // A failure nobody asked about stays quiet.
    updater=pda::Updater(); updater.begin(slot,"v0.3.0"); phone.receive("{\"t\":\"ota\",\"n\":100000}"); blocks(0,2000); phone.receive("{\"t\":\"ota\",\"abort\":1}"); pump(); require(updater.state()==State::Idle&&!lv_obj_get_child_cnt(top),"silent failure");
    // A map: the same window with its own words, and the screen of the installation.
    updater=pda::Updater(); updater.begin(slot,"v0.3.0"); updater.setMap(slot,1); phone.receive("{\"t\":\"ota\",\"n\":9000,\"kind\":\"map\"}");
    { std::string f("\1\0\0\0\0PDAA\1\0\0\0\x28\x23\0\0",17); f.resize(5+4000,'m'); phone.receive(f); phoneOutput(phone); launch("ajustes"); ask(); require(chatTextPresent(top,"Atualizar o mapa")&&chatTextPresent(top,"44%"),"map progress"); phoneShot("map-progress.ppm");
      f=std::string("\1\xa0\x0f\0\0",5)+std::string(4000,'m'); phone.receive(f); f=std::string("\1\x40\x1f\0\0",5)+std::string(1000,'m'); phone.receive(f); phone.receive("{\"t\":\"ota\",\"end\":1}"); pump(); }
    require(chatTextPresent(top,"Mapa novo pronto")&&findButton(top,"Reiniciar"),"map ready"); phoneShot("map-ready.ppm"); lv_event_send(findButton(top,"Depois"),LV_EVENT_CLICKED,nullptr); pump();
    pda::Shell::showMapInstall(0); pda::Shell::showMapInstall(43); require(chatTextPresent(top,"Instalando o mapa novo"),"map installation"); save("map-install.ppm"); pda::Shell::showMapInstall(100); require(!lv_obj_get_child_cnt(top),"installation over");
    updater=pda::Updater(); updater.begin(slot,"v0.3.0"); home(); pump();
    // Without the map file.
    pda::Assets none; pda::maps::load(none); launch("mapa"); pump(); phoneShot("map-missing.ppm"); require(chatTextPresent(lv_scr_act(),"não está neste T-Deck"),"missing map explained"); home(); pump();
    lv_obj_clean(lv_scr_act()); lv_obj_clean(top);
}
