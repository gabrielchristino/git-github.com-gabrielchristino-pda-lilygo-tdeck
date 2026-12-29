// Phone app, notification banner, call, alarms and shared data on the screens.
struct PhoneHost { pda::PhoneState state=pda::PhoneState::Off; std::string code="ABCD-EFGH-JKLM"; bool wrong=false; unsigned codes=0; };
static PhoneHost phoneHost;
static std::vector<std::string> phoneOutput(pda::Companion &c) { std::vector<std::string> all; std::string m; while(c.next(m)) all.push_back(m); return all; }
static bool phoneSent(pda::Companion &c,const char *text) { for(const auto &m:phoneOutput(c)) if(m.find(text)!=std::string::npos) return true; return false; }
static void auditText(lv_obj_t *root) {
    if(lv_obj_has_flag(root,LV_OBJ_FLAG_HIDDEN)) return;
    if(lv_obj_check_type(root,&lv_label_class)) checkGlyphText(lv_obj_get_style_text_font(root,LV_PART_MAIN),lv_label_get_text(root),"phone screens");
    for(uint32_t i=0;i<lv_obj_get_child_cnt(root);++i) auditText(lv_obj_get_child(root,i));
}
static void phoneShot(const char *name) { save(name); auditText(lv_scr_act()); auditText(lv_layer_top()); }
static void phoneTests() {
    Memory memory; Host platform; platform.epoch=1798459200; // 2026-12-28 12:00 UTC
    pda::System system; pda::Shell view; pda::Companion phone;
    lv_obj_clean(lv_scr_act()); lv_obj_clean(lv_layer_top()); shell=&view; systemState=&system;
    system.begin(&memory,&platform,milliseconds); system.state.preferences.timezoneMinutes=-180; system.state.preferences.sound=true; system.configure(); phone.begin(system);
    pda::PhoneControl control; phoneHost=PhoneHost();
    control.state=[] { return phoneHost.state; }; control.code=[] { return phoneHost.code; }; control.wrongCode=[] { return phoneHost.wrong; };
    control.enable=[](bool on) { phoneHost.state=on?pda::PhoneState::Waiting:pda::PhoneState::Off; };
    control.newCode=[] { ++phoneHost.codes; phoneHost.code="WXYZ-2345-6789"; };
    view.setPhone(phone,control); view.begin(true,system); pump();
    auto online=[&](bool on) { phoneHost.state=on?pda::PhoneState::Connected:pda::PhoneState::Waiting; if(on) phone.connected(milliseconds,80); else phone.disconnected(); phoneOutput(phone); pump(400); };
    // Alarms.
    launch("relogio"); click("Alarmes"); phoneShot("alarms-empty.ppm"); click("Novo");
    require(system.state.alarms.size()==1 && system.state.session.editing,"new alarm opens its form");
    fill(0,"730"); fill(1,"Academia"); click("seg"); click("qua"); click("sex"); phoneShot("alarm-form.ppm");
    click("qua"); click("Salvar");
    auto &alarm=system.state.alarms[0];
    require(alarm.hour==7&&alarm.minute==30&&alarm.days==17&&alarm.enabled&&alarm.label=="Academia","alarm time, days and name");
    const uint32_t firstAlarm=alarm.id;
    click("Novo"); fill(0,"25"); click("Salvar"); require(chatTextPresent(lv_scr_act(),"Hora inválida"),"invalid alarm time is explained"); click("Voltar");
    fill(0,"22:05"); click("Ligado"); click("Salvar"); require(system.state.alarms[1].hour==22&&!system.state.alarms[1].enabled,"alarm turned off"); phoneShot("alarms.ppm");
    // Keyboard only: the row, the day buttons and back.
    input(pda::Action::Move,0,1); input(pda::Action::Activate,0,0,13); require(system.state.session.document==firstAlarm,"ball opens the first alarm");
    input(pda::Action::Activate,0,0,13); input(pda::Action::Move,0,1); input(pda::Action::Move,0,1); input(pda::Action::Move,1,0); input(pda::Action::Activate,0,0,13);
    require(system.state.session.draft[2]!="17","ball reaches the day buttons"); input(pda::Action::Home); require(system.state.session.view==0&&system.state.alarms[0].days!=17,"back keeps a valid alarm");
    input(pda::Action::Home); require(system.state.session.view==5,"back returns to the clock"); 
    click("Alarmes"); system.state.alarms[0].days=0; system.state.alarms[0].at=0; pump(1100);
    platform.epoch=1798459200+(7*60+30-9*60)*60+86400; const unsigned alerts=platform.alerts; pump(1100);
    require(platform.alerts>alerts&&system.notification().find("Academia")!=std::string::npos&&system.timerAlertActive(),"alarm rings"); phoneShot("alarm-ringing.ppm");
    input(pda::Action::Activate); require(!system.state.alarms[0].enabled,"an alarm without days rings once"); pump(400);
    // First connection.
    launch("celular"); require(system.state.session.home,"the phone app is never the saved session"); phoneShot("phone-off.ppm");
    input(pda::Action::Activate,0,0,13); pump(); require(phoneHost.state==pda::PhoneState::Waiting&&chatTextPresent(lv_scr_act(),"ABCD-EFGH-JKLM"),"connecting shows the code"); phoneShot("phone-code.ppm");
    click("Novo código"); click("Cancelar"); require(!phoneHost.codes,"new code can be cancelled"); click("Novo código"); phoneShot("phone-new-code.ppm"); click("Trocar"); require(phoneHost.codes==1&&chatTextPresent(lv_scr_act(),"WXYZ"),"new code");
    phoneHost.wrong=true; input(pda::Action::Home); launch("celular"); phoneShot("phone-wrong-code.ppm"); phoneHost.wrong=false;
    online(true); require(chatTextPresent(lv_scr_act(),"Nada tocando"),"connected"); phoneShot("phone-empty.ppm"); require(chatTextPresent(lv_scr_act(),"Conexão"),"tabs");
    home(); pump();
    // Weather, banner and badge at the home.
    phone.receive("{\"t\":\"weather\",\"temp\":297,\"hi\":301,\"lo\":291,\"code\":801,\"txt\":\"Parcialmente nublado\",\"loc\":\"Aqui\"}");
    const unsigned before=platform.alerts;
    phone.receive("{\"t\":\"notify\",\"id\":7,\"src\":\"Mensagens\",\"title\":\"Tamires\",\"body\":\"Oi! Vamos almoçar amanhã? 😀\",\"reply\":true}"); pump();
    require(platform.alerts==before+1&&chatTextPresent(lv_layer_top(),"Tamires"),"banner with sound"); phoneShot("home-phone.ppm");
    type("no"); require(!shell->atHome()||chatTextPresent(lv_scr_act(),"no|"),"typing goes on under a banner"); input(pda::Action::Home);
    lv_event_send(lv_obj_get_child(lv_layer_top(),lv_obj_get_child_cnt(lv_layer_top())-1),LV_EVENT_CLICKED,nullptr); pump();
    require(!strcmp(title(),"Mensagens")&&chatTextPresent(lv_scr_act(),"almoçar")&&!phone.unread(),"banner opens the notification"); phoneShot("phone-notice.ppm");
    type("Claro"); require(chatTextPresent(lv_scr_act(),"Para Tamires"),"typing starts the reply"); 
    phone.receive("{\"t\":\"notify\",\"id\":8,\"src\":\"Email\",\"title\":\"Conta de luz\",\"body\":\"Vence dia 5\"}"); pump(400);
    type("!"); phoneShot("phone-reply.ppm"); input(pda::Action::Activate,0,0,13); pump();
    require(phoneSent(phone,"Claro!"),"reply sent"); pump(7000); require(!chatTextPresent(lv_layer_top(),"Conta de luz"),"banner closes by itself");
    for(int i=0;i<45;++i) phone.receive("{\"t\":\"notify\",\"id\":"+std::to_string(100+i)+",\"src\":\"App\",\"title\":\"Aviso "+std::to_string(i)+"\",\"body\":\"Texto\"}");
    launch("mensagens"); pump(400); require(phone.notices().size()==40,"bounded list"); phoneShot("phone-notices.ppm");
    input(pda::Action::Activate,0,0,13); require(chatTextPresent(lv_scr_act(),"Dispensar"),"Enter opens the first notification"); click("Dispensar"); require(phoneSent(phone,"\"dismiss\"")&&phone.notices().size()==39,"dismissed on both");
    click("Limpar avisos"); pump(400); require(phone.notices().empty()&&!findButton(lv_scr_act(),"Limpar avisos"),"all dismissed"); phoneOutput(phone);
    // Music.
    phone.receive("{\"t\":\"musicinfo\",\"artist\":\"Tom Jobim\",\"track\":\"Águas de Março\"}"); phone.receive("{\"t\":\"musicstate\",\"state\":\"play\"}"); launch("celular"); pump(400); phoneShot("phone-music.ppm");
    type(" "); require(phoneSent(phone,"pause"),"space pauses"); type("n"); require(phoneSent(phone,"next"),"next track"); type("+"); require(phoneSent(phone,"volumeup"),"volume");
    phone.receive("{\"t\":\"phone\",\"bat\":64}"); type("2"); pump(400); phoneShot("phone-link.ppm");
    lv_event_send(findButton(lv_scr_act(),"Procurar o celular"),LV_EVENT_CLICKED,nullptr); pump(); require(phoneSent(phone,"findPhone")&&phone.finding(),"find phone"); click("Parar de tocar o celular"); require(!phone.finding(),"stop finding");
    click("Som dos avisos"); require(!system.state.sync.sound,"notification sound off"); click("Som dos avisos");
    // Call: letters do nothing, the choice is explicit.
    launch("notas"); click("Novo"); type("abc"); const std::string typed=system.state.notes.back().text;
    phone.receive("{\"t\":\"call\",\"cmd\":\"incoming\",\"name\":\"Tamires\",\"number\":\"+55 11 99999-0000\"}"); phoneOutput(phone); pump(); phoneShot("phone-call.ppm");
    type("xyz"); require(system.state.notes.back().text==typed&&phoneOutput(phone).empty(),"letters are ignored during a call"); 
    input(pda::Action::Move,-1,0); input(pda::Action::Activate); require(phoneSent(phone,"accept")&&!chatTextPresent(lv_layer_top(),"Atender"),"call accepted"); phone.receive("{\"t\":\"call\",\"cmd\":\"start\"}"); pump();
    launch("celular"); require(chatTextPresent(lv_scr_act(),"Em chamada"),"active call"); lv_event_send(findButton(lv_scr_act(),"Em chamada"),LV_EVENT_CLICKED,nullptr); pump(); require(phoneSent(phone,"\"end\""),"hang up"); phone.receive("{\"t\":\"call\",\"cmd\":\"end\"}");
    phone.receive("{\"t\":\"call\",\"cmd\":\"incoming\",\"number\":\"123\"}"); pump(); input(pda::Action::Backspace); require(phoneSent(phone,"ignore"),"silence"); phone.receive("{\"t\":\"call\",\"cmd\":\"end\"}"); pump();
    // Emoji: inside the text, and the panel by key, by the two colons and by the button.
    phone.receive("{\"t\":\"notify\",\"id\":70,\"src\":\"WhatsApp\",\"title\":\"Tamires 🌻\",\"body\":\"Kkkk 😂🫠🫡 combinado 👍🏽❤️ 🇧🇷 até lá 🤷‍♀️\",\"reply\":true}"); pump(); phoneShot("emoji-banner.ppm");
    launch("mensagens"); lv_event_send(findButton(lv_scr_act(),"Tamires 🌻"),LV_EVENT_CLICKED,nullptr); pump(); phoneShot("emoji-notice.ppm");
    type("Ok ::"); require(lv_obj_get_child_cnt(lv_layer_top())==1,"two colons open the panel"); phoneShot("emoji-recent.ppm");
    input(pda::Action::Backspace); require(chatTextPresent(lv_scr_act(),"Ok ::"),"closing puts the colons back"); input(pda::Action::Backspace); type(":");
    type("2"); input(pda::Action::Move,1,0); input(pda::Action::Move,0,1); phoneShot("emoji-faces.ppm"); require(pda_emoji_code(0,48)==0x1FAE0&&pda_emoji_code(0,49)==0x1FAE1&&pda_emoji_image(0x1FAE1),"melting and saluting faces"); type("  "); input(pda::Action::Activate,0,0,13); pump();
    require(!lv_obj_get_child_cnt(lv_layer_top())&&chatTextPresent(lv_scr_act(),"Ok 🥰🥰🥰"),"space adds and stays, Enter adds and closes"); phoneShot("emoji-reply.ppm");
    input(pda::Action::Activate,0,0,13); pump(); require(phoneSent(phone,"Ok 🥰🥰🥰"),"emoji sent"); require(shell->takeEmojiChanged()&&shell->emojiRecent()=="1F970 ","recent emoji");
    for(char page='3';page<='7';++page) { launch("notas"); click("Novo"); click("😀"); type(std::string(1,page).c_str()); save((std::string("emoji-page")+page+".ppm").c_str()); input(pda::Action::Move,0,-1); input(pda::Action::Move,1,0); input(pda::Action::Home); require(system.state.notes.back().text.empty(),"nothing chosen"); }
    click("😀"); input(pda::Action::Activate,0,0,13); type("oi"); require(system.state.notes.back().text=="🥰oi","emoji in a note, recent first"); phoneShot("emoji-note.ppm"); input(pda::Action::Backspace); input(pda::Action::Backspace); input(pda::Action::Backspace); require(system.state.notes.back().text.empty(),"backspace takes a whole emoji");
    phone.receive("{\"t\":\"notify-\",\"id\":70}"); phoneOutput(phone); pump(400);
    // SMS.
    { pda::Contact c; c.id=system.state.allocateId(); c.name="Tamires Alves"; c.phone="+55 11 98888-0001"; system.state.contacts.push_back(c); c.id=system.state.allocateId(); c.name="Ângela"; c.phone="11 97777-0002"; system.state.contacts.push_back(c); c.id=system.state.allocateId(); c.name="Sem telefone"; c.phone=""; system.state.contacts.push_back(c); }
    launch("sms"); require(!strcmp(title(),"Mensagens")&&phoneSent(phone,"sms-get")&&system.state.session.home,"the app asks for the conversations"); phoneShot("sms-loading.ppm");
    phone.receive("{\"t\":\"sms-end\",\"ok\":false}"); pump(400); require(chatTextPresent(lv_scr_act(),"toque em Permitir"),"permission explained"); phoneShot("sms-denied.ppm");
    const auto now=platform.epoch;
    auto from=[&](int id,const char *tel,bool me,int ago,const char *text,bool fresh=false) { phone.receive("{\"t\":\"sms-msg\",\"id\":"+std::to_string(id)+",\"tel\":\""+tel+"\",\"me\":"+(me?"true":"false")+",\"at\":"+std::to_string(now-ago)+",\"msg\":\""+text+"\",\"new\":"+(fresh?"true":"false")+"}"); };
    from(5,"+5511988880001",false,60,"Cheguei! Tô na porta 😅",true); from(4,"11988880001",true,600,"Tá chegando?"); from(3,"+5511988880001",false,90000,"Amanhã eu passo aí pra gente resolver aquilo, pode ser? Levo o bolo 🎂"); from(2,"BANCO",false,5000,"Compra aprovada."); phone.receive("{\"t\":\"sms-end\",\"ok\":true}"); pump(400);
    require(chatTextPresent(lv_scr_act(),"Tamires Alves")&&chatTextPresent(lv_scr_act(),"BANCO"),"conversations with the contact's name"); phoneShot("sms-list.ppm");
    input(pda::Action::Activate,0,0,13); pump(); require(!strcmp(title(),"Tamires Alves")&&chatTextPresent(lv_scr_act(),"na porta")&&!phone.smsBox().unread(),"Enter opens the newest"); phoneShot("sms-thread.ppm");
    type("Ja vou "); click("😀"); input(pda::Action::Activate,0,0,13); from(6,"+5511988880001",false,10,"Anda logo"); pump(400); require(chatTextPresent(lv_scr_act(),"Anda logo")&&chatTextPresent(lv_scr_act(),"Ja vou 🥰"),"new message while writing"); phoneShot("sms-writing.ppm");
    input(pda::Action::Home); lv_event_send(findButton(lv_scr_act(),"Tamires Alves"),LV_EVENT_CLICKED,nullptr); pump(); require(chatTextPresent(lv_scr_act(),"Ja vou 🥰"),"draft kept"); phoneOutput(phone);
    input(pda::Action::Activate,0,0,13); pump(); { const auto sent=phoneOutput(phone); unsigned n=0; for(const auto &m:sent) n+=m.find("\"sms\"")!=std::string::npos&&m.find("Ja vou 🥰")!=std::string::npos&&m.find("5511988880001")!=std::string::npos; require(n==1,"sent once"); }
    require(chatTextPresent(lv_scr_act(),"Enviando"),"leaving"); phone.receive("{\"t\":\"sms\",\"n\":1,\"ok\":false,\"why\":\"radio\"}"); pump(400); require(chatTextPresent(lv_scr_act(),"Não enviado")&&chatTextPresent(lv_scr_act(),"Confira o sinal")&&!lv_obj_get_child_cnt(lv_layer_top()),"the result stays in the conversation"); phoneShot("sms-failed.ppm");
    input(pda::Action::Activate,0,0,13); pump(); require(phoneOutput(phone).empty(),"an empty message is not sent"); input(pda::Action::Backspace); require(!strcmp(title(),"Mensagens"),"backspace leaves an empty field");
    lv_event_send(findButton(lv_scr_act(),"BANCO"),LV_EVENT_CLICKED,nullptr); pump(); require(chatTextPresent(lv_scr_act(),"não recebe resposta"),"sender without number"); phoneShot("sms-sender.ppm"); input(pda::Action::Home);
    type("n"); require(chatTextPresent(lv_scr_act(),"Ângela")&&!chatTextPresent(lv_scr_act(),"Sem telefone"),"contacts with a number"); phoneShot("sms-pick.ppm"); type("ange"); require(!chatTextPresent(lv_scr_act(),"Tamires"),"search without accents"); phoneShot("sms-search.ppm");
    input(pda::Action::Activate,0,0,13); pump(); require(!strcmp(title(),"Ângela")&&chatTextPresent(lv_scr_act(),"Nova conversa"),"new conversation"); phoneShot("sms-new.ppm");
    input(pda::Action::Home); type("n"); type("11 96666 0003"); require(chatTextPresent(lv_scr_act(),"Escrever para 11966660003"),"typed number"); input(pda::Action::Activate,0,0,13); pump(); type("oi"); online(false); phoneOutput(phone); click("Enviar"); require(chatTextPresent(lv_scr_act(),"O texto continua aqui")&&chatTextPresent(lv_scr_act(),"oi"),"offline keeps the text"); online(true);
    input(pda::Action::Home); input(pda::Action::Home); pump(); require(shell->atHome(),"back to the home"); phoneOutput(phone); system.state.contacts.clear();
    // Data from the phone: open lists follow it and read-only records open whole.
    phone.receive("{\"t\":\"sync-ask\",\"lib\":\"L1\",\"all\":false,\"k\":\"ncea\"}"); pump(); phoneOutput(phone);
    launch("agenda"); phone.receive("{\"t\":\"put\",\"k\":\"e\",\"u\":\"w1\",\"h\":\"h1\",\"lock\":true,\"force\":false,\"r\":{\"title\":\"Tomar remédio\",\"start\":1798545600,\"end\":0,\"remind\":0,\"detail\":\"\"}}"); pump(400);
    if(!system.state.appointments.empty()) {
        require(system.locked(system.state.appointments[0].id),"locked record");
        require(chatTextPresent(lv_scr_act(),"Tomar remédio"),"the open list shows new data"); input(pda::Action::Move,0,1); input(pda::Action::Activate,0,0,13);
        require(chatTextPresent(lv_scr_act(),"Só dá para mudar")&&system.state.session.view==0,"read-only event"); phoneShot("agenda-locked.ppm"); click("Voltar");
    } else require(false,"event from the phone");
    launch("celular"); online(false); require(chatTextPresent(lv_scr_act(),"Procurando o celular"),"known phone away"); phoneShot("phone-away.ppm"); click("Desligar"); require(phoneHost.state==pda::PhoneState::Off,"link turned off");
#ifdef PDA_CHAT
    // Morning summary: once a day, on the first use, and only when the list file was read.
    {
        const int64_t before=platform.epoch; const auto count=[&]{unsigned n=0; for(const auto &x:phone.notices()) n+=x.title=="Bom dia!"; return n;};
        phoneHost.state=pda::PhoneState::Waiting; platform.epoch=before-before%86400+86400+10*3600; home(); pump(400); input(pda::Action::Move,0,1); pump(400); require(!count(),"no summary before the settings are read");
        shell->requests().decode(""); pump(400); require(!count(),"no summary without someone there"); input(pda::Action::Move,0,1); pump(400);
        require(count()==1&&chatTextPresent(lv_layer_top(),"Bom dia!"),"morning summary"); phoneShot("morning-banner.ppm");
        lv_event_send(lv_obj_get_child(lv_layer_top(),lv_obj_get_child_cnt(lv_layer_top())-1),LV_EVENT_CLICKED,nullptr); pump(); require(chatTextPresent(lv_scr_act(),"Hoje, "),"banner opens the summary"); phoneShot("morning-summary.ppm");
        click("Dispensar"); home(); input(pda::Action::Move,0,1); pump(400); require(!count(),"once a day"); platform.epoch+=86400; shell->requests().setMorning(false); input(pda::Action::Move,0,1); pump(400); require(!count(),"turned off");
        phoneHost.state=pda::PhoneState::Off; platform.epoch=before;
    }
#endif
    home(); require(system.save(),"saves"); pda::System again; require(again.begin(&memory,&platform,0)==pda::LoadResult::Loaded&&again.state.alarms.size()==2&&again.state.sync.links.size()==1,"alarms and links reload");
    puts("phone: alarms, first connection, banner, reply, music, find, calls, shared data and disconnection OK");
}
