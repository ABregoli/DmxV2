#pragma once
#include "dmx_output.hpp"
#include "show.hpp"
#include "widgets.hpp"

#include <FL/Fl_Double_Window.H>

#include <array>
#include <string>
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Choice;
class Fl_Color_Chooser;
class Fl_Hold_Browser;
class Fl_Input;
class Fl_Light_Button;
class Fl_Menu_Bar;
class Fl_Multi_Browser;
class Fl_Progress;
class Fl_Slider;
class Fl_Spinner;
class Fl_Value_Input;
class Fl_Value_Slider;

class MainWindow : public Fl_Double_Window {
public:
    MainWindow(Show& show, DmxOutput& out, const std::string& dataDir);
    ~MainWindow() override;

    void loadStartup();     // carica l'ultimo show e le impostazioni
    void shutdown();        // salva, blackout, chiude la porta
    int handle(int e) override;

private:
    // costruzione
    void buildToolbar();
    void buildLightsTab(int x, int y, int w, int h);
    void buildChannelsTab(int x, int y, int w, int h);
    void buildCueTab(int x, int y, int w, int h);

    // scaletta
    int currentList() const;
    int selectedCue() const;
    void refreshCueLists(int select = -2);
    void refreshCues(int selectCue = -2);
    void onCueSelect();
    void cueNewList();
    void cueRenameList();
    void cueDeleteList();
    void cueRecord();
    void cueRecapture();
    void cueFromScene();
    void cueMove(int dir);
    void cueDuplicate();
    void cueDelete();
    void cuePreview();
    void cueEditApply();
    void cueGo();
    void cueBack();
    void cueStop();
    void cuePause();
    void updatePlaybackUi();

    // porte / uscita
    void refreshPorts();
    void toggleConnect();
    void applyOutputSettings();

    // nodi
    void refreshFixtures(bool keepSelection = true);
    std::vector<int> selectedIds() const;
    void onFixtureSelect();
    void addFixture();
    void editFixture();
    void removeFixtures();
    void identifySelected();
    void selectAll(bool on);

    // colore
    void applyColor(bool rgb, bool white, bool intensity, int fadeMs);
    void applySwatch(int idx);
    void loadLookIntoControls(const Look& l);
    // effetti (strobo / funzione / velocità)
    void refreshFxControls();          // abilita i controlli e riempie la lista funzioni in base al profilo
    void applyFx(bool strobe, bool fx, bool speed);
    void onFxChoice();
    void syncFxChoice(int value);
    void reassignFixtures();
    void updatePreview();

    // scenari
    void refreshScenes();
    void saveScene();
    void recallScene();
    void deleteScene();

    // canali
    void updateFaderLabels();
    void onFader(int i);

    // file
    void newShow();
    void openShow();
    void saveShowAs();
    bool saveTo(const std::string& path, bool quiet);
    bool loadFrom(const std::string& path, bool quiet);
    json::Value settingsJson() const;
    void applySettingsJson(const json::Value& s);

    void tick();            // timer 10 Hz: stato, monitor, autosalvataggio
    static void tickCb(void* d);
    void setStatus(const std::string& s);

    Show& show_;
    DmxOutput& out_;
    std::string dataDir_;
    std::string autosavePath_;
    std::string currentFile_;
    uint64_t savedRev_ = 0;
    uint64_t shownRev_ = 0;
    double lastChange_ = 0;
    bool wasRunning_ = false;
    bool closing_ = false;

    std::vector<PortInfo> ports_;
    std::string preferredPort_;

    // widget
    Fl_Menu_Bar* menu_ = nullptr;
    Fl_Choice* portChoice_ = nullptr;
    Fl_Light_Button* connectBtn_ = nullptr;
    Fl_Spinner* fpsSpin_ = nullptr;
    Fl_Choice* breakChoice_ = nullptr;
    Fl_Spinner* chanSpin_ = nullptr;
    Fl_Box* outInfo_ = nullptr;
    Fl_Box* status_ = nullptr;

    Fl_Multi_Browser* fixBrowser_ = nullptr;
    Fl_Color_Chooser* chooser_ = nullptr;
    Fl_Box* preview_ = nullptr;
    Fl_Value_Slider* whiteSl_ = nullptr;
    Fl_Value_Slider* intensSl_ = nullptr;
    Fl_Value_Input* fadeIn_ = nullptr;
    Fl_Value_Slider* masterSl_ = nullptr;
    Fl_Light_Button* blackoutBtn_ = nullptr;
    Fl_Box* targetInfo_ = nullptr;
    Fl_Value_Slider* strobeSl_ = nullptr;
    Fl_Choice* fxChoice_ = nullptr;
    Fl_Value_Slider* fxSl_ = nullptr;
    Fl_Value_Slider* speedSl_ = nullptr;
    Fl_Box* fxInfo_ = nullptr;
    std::vector<FxRange> fxRanges_;
    std::string fxInfoTxt_;

    Fl_Hold_Browser* sceneBrowser_ = nullptr;
    Fl_Input* sceneName_ = nullptr;
    Fl_Value_Input* sceneFade_ = nullptr;
    Fl_Check_Button* sceneOnlySel_ = nullptr;

    Fl_Spinner* faderStart_ = nullptr;
    std::array<Fl_Slider*, 16> faders_{};
    std::array<Fl_Box*, 16> faderVal_{};
    std::array<Fl_Box*, 16> faderNum_{};
    std::array<std::string, 16> faderValTxt_, faderNumTxt_;
    ChannelMonitor* monitor_ = nullptr;

    struct SwatchRef { MainWindow* mw; int idx; };
    std::array<SwatchRef, 10> swatchRefs_{};
    struct FaderRef { MainWindow* mw; int idx; };
    std::array<FaderRef, 16> faderRefs_{};

    // scaletta
    Fl_Choice* listChoice_ = nullptr;
    Fl_Check_Button* loopChk_ = nullptr;
    Fl_Hold_Browser* cueBrowser_ = nullptr;
    Fl_Choice* sceneChoice_ = nullptr;
    Fl_Input* cueName_ = nullptr;
    Fl_Value_Input* cueFade_ = nullptr;
    Fl_Choice* cueTrigger_ = nullptr;
    Fl_Value_Input* cueWait_ = nullptr;
    Fl_Button* goBtn_ = nullptr;
    Fl_Light_Button* pauseBtn_ = nullptr;
    Fl_Box* pbInfo_ = nullptr;
    Fl_Progress* pbProgress_ = nullptr;
    CueTimeline* timeline_ = nullptr;
    std::string pbInfoTxt_, pbProgTxt_;
    uint64_t cueRev_ = 0;
    int shownCue_ = -3, shownList_ = -3;

    std::string statusTxt_, outInfoTxt_, targetTxt_;
    std::vector<std::string> sceneNames_;
};
