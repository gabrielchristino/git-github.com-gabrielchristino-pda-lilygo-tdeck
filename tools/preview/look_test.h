// The everyday apps with plenty of data: agenda by day, calendar panel, cards and groups.
static void lookTests() {
    Memory memory; Host platform; platform.epoch=1798459200; // 2026-12-28 09:00 at UTC-3, a Monday.
    pda::System system; pda::Shell view; pda::Companion phone;
    lv_obj_clean(lv_scr_act()); lv_obj_clean(lv_layer_top()); shell=&view; systemState=&system;
    system.begin(&memory,&platform,milliseconds); auto &s=system.state; s.preferences.timezoneMinutes=-180; system.configure(); phone.begin(system);
    pda::PhoneControl control; phoneHost=PhoneHost(); control.state=[] { return phoneHost.state; }; control.code=[] { return phoneHost.code; }; control.wrongCode=[] { return false; }; control.enable=[](bool) {};
    view.setPhone(phone,control); view.begin(true,system); pump(); auto *screen=lv_scr_act(); const int64_t now=platform.epoch,day=86400;
    auto event=[&](const char *name,int64_t start,int64_t end,const char *detail="") { pda::Appointment x; x.id=s.allocateId(); x.title=name; x.start=start; x.end=end; x.detail=detail; s.appointments.push_back(x); };
    event("Buscar a Isabel na escola",now+2400,now+6000,"Portão dos fundos"); event("Jantar com a mãe",now+11*3600,0); event("Dentista",now+day+5*3600,now+day+6*3600,"Levar o exame");
    event("Aniversário do pai",now+3*day-9*3600,now+4*day-9*3600); event("Revisão do carro",now+20*day,0); event("Mercado",now-7200,now-3600);
    launch("agenda"); require(chatTextPresent(screen,"faltam 40 min")&&chatTextPresent(screen,"hoje 09:40 até 10:40"),"the next one and how long it takes"); phoneShot("look-agenda.ppm");
    for(const char *text:{"Hoje","Amanhã","Esta semana","Depois","Já passaram","dia todo"}) require(chatTextPresent(screen,text),text);
    platform.epoch+=600; pump(1100); require(chatTextPresent(screen,"faltam 30 min"),"the time left goes on"); platform.epoch+=2400; pump(1100); require(chatTextPresent(screen,"Agora"),"it is happening"); platform.epoch=now; pump(1100);
    for(int i=0;i<5;++i) input(pda::Action::Move,0,1); phoneShot("look-agenda-more.ppm");
    for(int i=0;i<8;++i) input(pda::Action::Move,0,-1); input(pda::Action::Move,0,1); input(pda::Action::Activate,0,0,13); require(chatTextPresent(screen,"Portão dos fundos")&&chatTextPresent(screen,"Editar"),"the event opens whole"); phoneShot("look-event.ppm");
    input(pda::Action::Activate,0,0,13); require(s.session.editing&&s.session.draft.size()==5,"edit from the card"); input(pda::Action::Home); require(s.session.view==0,"back to the list");
    lv_event_send(findButton(screen,"Dentista"),LV_EVENT_CLICKED,nullptr); pump(); click("Excluir"); click("Confirmar"); require(s.appointments.size()==5,"delete from the card");
    // Calendar: the chosen day beside the month.
    launch("calendario"); require(chatTextPresent(screen,"segunda, 28")&&chatTextPresent(screen,"Jantar"),"the day's events on the side"); phoneShot("look-calendar.ppm");
    event("Quarto",now+3600,0); event("Quinto",now+7200,0); system.changed(true); type("d"); type("a"); require(chatTextPresent(screen,"e mais"),"more than fit"); phoneShot("look-calendar-full.ppm");
    // Notes and drawings as cards, the newest first.
    for(const char *text:{"Compras|leite, pão, café, banana e o remédio da mãe que acabou","Ideias|horta na varanda","Senha do portão|perguntar ao pai","Filmes|para ver com a Isabel no fim de semana","Viagem|ver passagem e hotel"}) {
        const std::string all=text; const auto cut=all.find('|'); pda::Note x; x.id=s.allocateId(); x.title=all.substr(0,cut); x.text=all.substr(cut+1); s.notes.push_back(x); }
    launch("notas"); phoneShot("look-notes.ppm"); input(pda::Action::Move,0,1); input(pda::Action::Move,1,0); input(pda::Action::Activate,0,0,13); require(s.session.document==s.notes[3].id,"the ball walks through the cards"); input(pda::Action::Home);
    for(int i=0;i<3;++i) { pda::Sketch x; x.id=s.allocateId(); x.title="Desenho "+std::to_string(i+1); for(int k=0;k<9;++k) x.line(20+k*28,20+i*20,144,100-i*20,true,i); s.sketches.push_back(x); }
    launch("desenho"); phoneShot("look-drawings.ppm");
    // Clock with an alarm; a contact that goes to the SMS app.
    { pda::Alarm a; a.id=s.allocateId(); a.hour=6; a.minute=30; a.days=31; a.label="Trabalho"; s.alarms.push_back(a); } system.changed(true); pump(1100); pump(1100);
    launch("relogio"); require(chatTextPresent(screen,"Amanhã 06:30")&&chatTextPresent(screen,"Trabalho"),"next alarm"); phoneShot("look-clock.ppm"); input(pda::Action::Text,0,0,'4'); click("10m"); pump(1100); phoneShot("look-timer.ppm"); require(findButton(screen,"Pausa"),"timer running"); click("Zerar");
    for(const char *name:{"Mãe","Pai","Tamires","Isabel"}) { pda::Contact c; c.id=s.allocateId(); c.name=name; c.phone="11 98888-000"+std::to_string(s.contacts.size()+1); s.contacts.push_back(c); }
    launch("contatos"); phoneShot("look-contacts.ppm"); lv_event_send(findButton(screen,"Mãe"),LV_EVENT_CLICKED,nullptr); pump(); phoneShot("look-contact.ppm"); phoneHost.state=pda::PhoneState::Connected; phone.connected(milliseconds,80); phoneOutput(phone); pump(400);
    click("SMS"); pump(); require(!strcmp(title(),"Mãe"),"SMS from the contact"); home();
    // Notifications of one conversation together.
    int id=0; for(const char *text:{"WhatsApp|Isabel|Oi pai","Gmail|Escola|Reunião na sexta","WhatsApp|Isabel|Posso ir na casa da vó?","WhatsApp|Mãe|Liga quando der","WhatsApp|Isabel|Volto às 18h"}) {
        const std::string all=text; const auto a=all.find('|'),b=all.find('|',a+1); phone.receive("{\"t\":\"notify\",\"id\":"+std::to_string(++id)+",\"src\":\""+all.substr(0,a)+"\",\"title\":\""+all.substr(a+1,b-a-1)+"\",\"body\":\""+all.substr(b+1)+"\",\"reply\":true}"); }
    phone.receive("{\"t\":\"sms-msg\",\"id\":9,\"tel\":\"11988880003\",\"me\":false,\"at\":"+std::to_string(platform.epoch+30)+",\"msg\":\"Cheguei bem!\",\"new\":true}");
    phone.receive("{\"t\":\"notify\",\"id\":20,\"src\":\"Mensagens\",\"title\":\"Tamires\",\"body\":\"Cheguei bem!\",\"reply\":true}"); phone.receive("{\"t\":\"weather\",\"temp\":297,\"hi\":301,\"lo\":291,\"code\":801,\"txt\":\"Nuvens\",\"loc\":\"Aqui\"}");
    pump(7000); pump(7000); home(); pump(400); phoneShot("look-home.ppm"); require(chatTextPresent(screen,"Cheguei bem!")&&chatTextPresent(screen,"faltam 40 min"),"the home shows the day"); phoneShot("look-home.ppm");
    input(pda::Action::Move,0,1); input(pda::Action::Activate,0,0,13); pump(); require(!strcmp(title(),"Tamires"),"the last message opens its conversation");
    launch("mensagens"); pump(400); phoneShot("look-notices.ppm"); require(chatTextPresent(screen,"WhatsApp (3)")&&!chatTextPresent(screen,"Mensagens  •"),"one row for each conversation, SMS not repeated");
    lv_event_send(findButton(screen,"Isabel"),LV_EVENT_CLICKED,nullptr); pump(); require(chatTextPresent(screen,"Oi pai")&&chatTextPresent(screen,"Volto às 18h")&&phone.unread()==2,"all of it open and read"); phoneShot("look-notice.ppm");
    phoneOutput(phone); click("Dispensar"); require(phone.notices().size()==3,"dismissed together");
    // Dark at night, or always when chosen.
    platform.epoch=now+11*3600; for(const char *name:{"agenda","notas","relogio","mensagens","calendario","calculadora","celular","contatos","jogos","ajustes","desenho","planilha","assistente"}) { launch(name); require(pda::style::dark,"dark at night"); pump(400); phoneShot((std::string("dark-")+name+".ppm").c_str()); }
    for(const char *key:{"1","2","3","4","5","6","9","0"}) { launch("jogos"); type(key); pump(400); phoneShot((std::string("dark-game-")+key+".ppm").c_str()); }
    launch("mapa"); click("Menu"); phoneShot("dark-map.ppm"); launch("contatos"); lv_event_send(findButton(screen,"Mãe"),LV_EVENT_CLICKED,nullptr); pump(); phoneShot("dark-contact.ppm"); click("Editar"); phoneShot("dark-form.ppm"); launch("clima"); pump(400); phoneShot("dark-weather.ppm");
    platform.epoch=now; launch("ajustes"); require(!pda::style::dark,"light by day"); lv_event_send(findButton(screen,"Tema"),LV_EVENT_CLICKED,nullptr); pump(); lv_event_send(findButton(screen,"Tema"),LV_EVENT_CLICKED,nullptr); pump(); require(pda::style::dark&&chatTextPresent(screen,"Escuro")&&view.look()[0]=='2',"dark by choice");
    lv_event_send(findButton(screen,"Tema"),LV_EVENT_CLICKED,nullptr); pump(); require(!pda::style::dark,"back to automatic"); home();
    launch("ajustes"); for(int i=0;i<8;++i) input(pda::Action::Move,0,1); phoneShot("look-settings.ppm"); home();
    lv_obj_clean(lv_scr_act()); lv_obj_clean(lv_layer_top());
}
