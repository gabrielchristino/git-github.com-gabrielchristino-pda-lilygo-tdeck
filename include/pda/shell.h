#pragma once
#include <lvgl.h>
#include "pda/catalog.h"
#include "pda/input.h"
#include "pda/workspace.h"
#include "pda/battery.h"
#include "pda/bluetooth.h"
#include "pda/companion.h"
#include "pda/phone_control.h"
#ifdef PDA_CHAT
#include "pda/assistant.h"
#endif
#include <map>
#include <memory>
#include <cstring>
#include <string>
#include <vector>

namespace pda {
class Shell {
public:
    void begin(bool touchReady, System &system);
    void handle(const InputEvent &event);
    void tick();
    void setTrackballStats(const TrackballStats &stats);
    void setGpsDiagnostic(const char *text);
    void setBatteryPercent(int percent);
    void setBatteryStats(const BatteryStats &stats);
    void setBluetoothRemote(const BluetoothRemote &remote) { remote_ = remote; }
    void setPhone(Companion &companion, const PhoneControl &control) { companion_ = &companion; phone_ = control; }
    static void showMapInstall(int percent); // Before begin(): nothing else is on the screen yet.
    void setUpdater(Updater &updater) { updater_ = &updater; }
    bool takeRestart() { const bool restart = restart_; restart_ = false; return restart; } // Into the new version.
    bool openBluetoothPeers();
    // Emoji used lately, for the panel. Loaded and saved by the caller, after the font.
    void setEmojiRecent(const std::string &hex);
    std::string emojiRecent() const;
    bool takeEmojiChanged() { const bool changed = emojiChanged_; emojiChanged_ = false; return changed; }
    // Theme and favorite apps, as a short text kept by the caller.
    void setLook(const std::string &text); std::string look() const;
    bool takeLookChanged() { const bool changed = lookChanged_; lookChanged_ = false; return changed; }
    bool atHome() const { return !current_; }
    void home() { pendingHome_ = true; }
#ifdef PDA_CHAT
    using ChatClassifier = bool (*)(const char *, int &);
    void setChatClassifier(ChatClassifier classify) { chatClassifier_ = classify; }
    bool chatActive() const { return current_ && current_->id == AppId::Chat; }
    size_t chatMessageCount() const { return chatMessages_.size(); }
    size_t chatDraftBytes() const { return chatInput_ ? strlen(lv_textarea_get_text(chatInput_)) : chatDraft_.size(); }
    int chatLastLabel() const { return chatLastLabel_; }
    RequestLog &requests() { return requests_; } // Loaded and saved by the caller.
#endif
private:
    struct HomeItem {
        enum Kind { App, Info, Note, Contact, Event, Calculate, NewNote, Ask, Talk, AllApps };
        Kind kind; const AppInfo *app; uint32_t id; lv_obj_t *object;
    };
#ifdef PDA_CHAT
    struct ChatMessage { bool user; std::string text; };
    ChatClassifier chatClassifier_ = nullptr;
    Assistant assistant_;
    struct AssistantLink : AssistantHost {
        explicit AssistantLink(Shell &owner) : shell(owner) {}
        int battery() const override;
        bool open(AppId app) override;
        Companion *companion() override { return shell.companion_; }
        RequestLog *requests() override { return &shell.requests_; }
        Shell &shell;
    } assistantHost_{*this};
    const AppInfo *chatOpen_ = nullptr;
    RequestLog requests_;
    bool used_ = false; // Someone touched the device since the last tick.
    void morningSummary();
    std::vector<ChatMessage> chatMessages_;
    std::string chatDraft_;
    lv_obj_t *chatLog_ = nullptr, *chatInput_ = nullptr, *chatHint_ = nullptr;
    bool chatSendPending_ = false, chatClearPending_ = false;
    int chatLastLabel_ = -1;
    void buildChat();
    void renderChatMessages();
    void handleChat(const InputEvent &event);
    void tickChat();
    void leaveChat();
    std::string chatResponse(const char *text);
    static void chatClicked(lv_event_t *event);
#endif
    // Phone app, notification banner and incoming call: ui/phone.cpp.
    enum class PhoneAct { None, Tab, Open, Back, Dismiss, DismissAll, Reply, Send, Enable, Disable, NewCode, Music, Find, Sync, Sound, HangUp, Banner, Call, Emoji, SmsNew, SmsTo, SmsSend, OpenPhone };
    Companion *companion_ = nullptr;
    PhoneControl phone_;
    PhoneAct phoneAct_ = PhoneAct::None;
    int phoneArgument_ = 0, phoneTab_ = 0, phoneShown_ = -1, callChoice_ = 1;
    int64_t phoneNotice_ = 0, bannerNotice_ = 0;
    bool phoneConfirm_ = false, callSilenced_ = false;
    std::string phoneReply_, phoneMessage_;
    uint32_t phoneRevision_ = 0, phoneBuilt_ = 0, bannerSince_ = 0, callSound_ = 0;
    std::vector<lv_obj_t *> phoneItems_;
    lv_obj_t *phoneInput_ = nullptr, *banner_ = nullptr, *call_ = nullptr, *callButtons_[3] = {}, *homePhone_ = nullptr, *homeNotices_ = nullptr;
    PhoneState phoneState() const { return phone_.state ? phone_.state() : PhoneState::Off; }
    bool phoneOpen() const { return current_ && current_->id == AppId::Phone; }
    lv_obj_t *phoneButton(const std::string &text, int x, int y, int width, PhoneAct act, int argument = 0, int height = 30);
    lv_obj_t *phoneRow(const std::string &title, const std::string &detail, int y, PhoneAct act, int argument, const std::string &side = "", const std::string &badge = "", uint32_t color = 0);
    std::vector<const PhoneNotice *> phoneGroup(const PhoneNotice &notice) const; // Same app and title, the newest first.
    lv_obj_t *phoneText(const std::string &text, const lv_font_t *font, int x, int y, int width, uint32_t color);
    void enterPhone(); void leavePhone(); void buildPhone(); void buildPhoneNotice(const PhoneNotice &notice);
    void handlePhone(const InputEvent &event); void tickPhone(); void phoneExecute(PhoneAct act, int argument);
    bool phoneBack();
    void tickOverlays(); void showBanner(const PhoneNotice &notice); void hideBanner();
    void tickCall(); void selectCall(int choice); void handleCall(const InputEvent &event);
    static void phoneClicked(lv_event_t *event);
    void moveItems(const InputEvent &event); std::string phoneMoment(int64_t at) const;
    // Messages app: ui/sms.cpp. One list with the SMS conversations and the phone's
    // notices. It shares the phone app's buttons and rows.
    struct Talk { std::string key, name, text, app; int64_t at; bool unread; unsigned count; uint32_t color; }; // Key: a number, or '@' and the notice.
    std::vector<Talk> talks() const; // Newest first.
    std::string smsOf(const PhoneNotice &notice) const; // The number, when the notice repeats an SMS of the box.
    void openTalk(const std::string &key); void openPhoneApp(); void rebuildPhone() { if (smsOpen()) buildSms(); else buildPhone(); }
    bool handleNotice(const InputEvent &event);
    enum class SmsView : uint8_t { List, Pick, Thread, Notice };
    SmsView smsView_ = SmsView::List, smsShown_ = SmsView::List;
    std::string smsNumber_, smsSearch_;
    std::vector<std::string> smsRows_; // The number behind each row.
    std::map<std::string, std::string> smsDrafts_;
    lv_obj_t *smsInput_ = nullptr, *smsLog_ = nullptr;
    bool smsOpen() const { return current_ && current_->id == AppId::Sms; }
    void enterSms(); void leaveSms(); void keepSmsDraft(); bool smsBack(); void openSmsThread(const std::string &number);
    void buildSms(); void buildSmsThread(); void renderSmsLog(); void sendSmsDraft();
    void smsExecute(PhoneAct act, int argument); void handleSms(const InputEvent &event); void tickSms();
    // Weather app: ui/weather.cpp.
    lv_obj_t *weatherHours_ = nullptr, *homeWeather_ = nullptr, *homeSky_ = nullptr;
    uint32_t weatherKey_ = 0;
    bool weatherOpen() const { return current_ && current_->id == AppId::Weather; }
    uint32_t weatherMoment() const;
    void enterWeather(); void leaveWeather(); void buildWeather(); void handleWeather(const InputEvent &event); void tickWeather();
    // System update: ui/update.cpp.
    enum class UpdateAct : uint8_t { None, Close, Restart };
    Updater *updater_ = nullptr;
    UpdateAct updateAct_ = UpdateAct::None;
    Updater::State updateShown_ = Updater::State::Idle;
    lv_obj_t *update_ = nullptr, *updateText_ = nullptr, *updateBar_ = nullptr, *updateButtons_[2] = {}, *updatePill_ = nullptr;
    int updateChoice_ = 0; bool updateLater_ = false, restart_ = false;
    uint32_t lastInput_ = 0;
    void openUpdate(); void buildUpdate(); void closeUpdate(); void tickUpdate(); void selectUpdate(int choice);
    void handleUpdate(const InputEvent &event); static void updateClicked(lv_event_t *event);
    // Emoji panel: ui/emoji_panel.cpp.
    lv_obj_t *emoji_ = nullptr;
    unsigned emojiPage_ = 0; int emojiCell_ = 0, emojiPick_ = -1; // Cell -1: the tabs.
    bool emojiColons_ = false, emojiChanged_ = false;
    std::vector<uint32_t> emojiRecent_;
    lv_obj_t *textTarget() const; uint32_t emojiAt(unsigned index) const;
    bool emojiShortcut(const InputEvent &event); void openEmoji(); void closeEmoji(); void chooseEmoji(unsigned index, bool stay);
    void handleEmoji(const InputEvent &event); void tickEmoji();
    static void emojiDraw(lv_event_t *event); static void emojiTouch(lv_event_t *event);
    static void remoteClicked(lv_event_t *event);
    void buildRemotePanel();
    void sendRemoteKey(uint8_t usage, uint8_t modifiers = 0);
    void sendRemoteCharacter(uint8_t character);
    void refreshRemote();
    void buildRemotePeers();
    void handleRemotePeers(const InputEvent &event);
    void tickRemotePeers();
    bool remoteManaging_ = false, remoteForgetConfirm_ = false;
    std::string remoteEditId_, remotePeerId_, remotePeerName_, remotePeerMessage_, remotePeerSignature_;
    enum class PeerAction { None, Select, Pair, Rename, Forget };
    PeerAction remotePeerAction_ = PeerAction::None;
    std::vector<BluetoothPeer> remotePeers_;
    uint32_t remotePeerPoll_ = 0;
    BluetoothRemote remote_;
    lv_obj_t *remoteStatus_ = nullptr;
    lv_obj_t *remotePanel_ = nullptr;
    lv_obj_t *remoteTabs_[4] = {};
    lv_obj_t *remoteModifiers_[4] = {};
    uint8_t remoteTab_ = 0, remoteMask_ = 0, remoteSymbols_ = 0;
    bool remoteRebuild_ = false;
    static void homeItemClicked(lv_event_t *event);
    static void backClicked(lv_event_t *event);
    static void alertClicked(lv_event_t *event);
    static void diagnosticClicked(lv_event_t *event);
    void selectDiagnostic(unsigned tab);
    void showHome();
    void showApp(const AppInfo &app);
    void buildHome();
    void buildResults();
    void refreshHome();
    void addHomeItem(HomeItem::Kind kind, lv_obj_t *object, const AppInfo *app, uint32_t id);
    void selectHome(size_t index);
    void openHomeItem(size_t index);
    void handleHome(const InputEvent &event);
    void goBack();
    void refreshDiagnostic();
    void layout(bool full);

    lv_obj_t *back_ = nullptr;
    lv_obj_t *title_ = nullptr;
    lv_obj_t *time_ = nullptr;
    lv_obj_t *battery_ = nullptr;
    lv_obj_t *body_ = nullptr;
    lv_obj_t *footer_ = nullptr;
    lv_obj_t *diagnostic_ = nullptr;
    lv_group_t *focus_ = nullptr;
    std::vector<HomeItem> homeItems_;
    size_t homeSelected_ = 0;
    int pendingItem_ = -1;
    std::string search_;
    lv_obj_t *homeClock_ = nullptr, *homeTitle_ = nullptr, *homeWhen_ = nullptr, *homeBadge_ = nullptr, *homeSkyText_ = nullptr;
    lv_obj_t *homeFace_ = nullptr, *homeName_ = nullptr, *homeText_ = nullptr, *homeTime_ = nullptr;
    std::string homeTalk_; uint32_t homeRevision_ = 0; int homeMinute_ = -1;
    bool homeApps_ = false, homeHeld_ = false; int pendingFavorite_ = -1;
    std::vector<AppId> favorites_;
    void buildApps(); void toggleFavorite(size_t index); void refreshTalk(); lv_obj_t *homeTile(const AppInfo &app, int x, int y, int height); void clearHome();
    AppId homeTarget_ = AppId::Agenda;
    uint32_t homeTargetId_ = 0;
    const AppInfo *current_ = nullptr;
    bool pendingBack_ = false;
    bool pendingHome_ = false;
    bool lookChanged_ = false, lookLoaded_ = false; void applyTheme();
    bool immersive_ = false;
    bool touchReady_ = false;
    bool keyNavigation_ = false;
    uint32_t events_ = 0;
    System *system_ = nullptr;
    std::unique_ptr<Workspace> workspace_;
    lv_obj_t *alert_ = nullptr;
    TrackballStats ball_;
    int16_t lastX_ = 0, lastY_ = 0;
    uint8_t lastKey_ = 0;
    unsigned diagnosticTab_ = 0;
    lv_obj_t *diagnosticTabs_[3] = {};
    lv_obj_t *batteryBar_ = nullptr;
    BatteryStats batteryStats_;
    char gpsText_[512] = "GPS: aguardando hardware";
};
} // namespace pda
