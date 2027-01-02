// Roomtune Studio Suite (the Roomtone studio app).
#include "StudioView.h"
#include "TitlePage.h"
#include "RoomtoneFonts.h"

namespace roomtone::ui {

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (Studio& st)
        : DocumentWindow ("Roomtune Studio Suite", col::bg, DocumentWindow::allButtons)
    {
        view = new StudioView (st);
        setContentOwned (view, true);
       #if JUCE_IOS || JUCE_ANDROID
        setTitleBarHeight (0);
        setFullScreen (true);   // the whole screen, like any iPad app
       #else
        setUsingNativeTitleBar (true);
        setIcon (juce::ImageCache::getFromMemory (RoomtoneFonts::RoomtoneIcon256_png, RoomtoneFonts::RoomtoneIcon256_pngSize));   // the window's / taskbar's icon
        setResizable (true, true);
        setResizeLimits (980, 600, 10000, 10000);
        centreWithSize (getWidth(), getHeight());
        if (juce::SystemStats::getEnvironmentVariable ("ROOMTONE_FULLSCREEN", {}) == "1")   // screen-size checks
            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) setBounds (d->userArea);
       #endif
        setVisible (true);
        if (juce::SystemStats::getEnvironmentVariable ("ROOMTONE_NO_TITLE", {}) != "1")   // the opening title page
        {
            auto* tp = new TitlePage();   // deletes itself when it has faded
            view->addAndMakeVisible (tp);
            tp->setBounds (view->getLocalBounds());
            tp->toFront (true);
        }
    }

    void closeButtonPressed() override
    {
        view->confirmDiscard ([] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); });
    }

    StudioView* view = nullptr;
};

class App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Roomtune Studio Suite"; }
    const juce::String getApplicationVersion() override { return ROOMTONE_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& args) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        studio = std::make_unique<Studio>();
        findSounds();
        auto songs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Roomtone");
        songs.createDirectory();
        auto toOpen = juce::File::createFileWithoutCheckingPath (args.unquoted().trim());
        if (args.isNotEmpty() && toOpen.existsAsFile() && toOpen.hasFileExtension ("roomtonepack"))
        {   // a pack double-clicked: unpacked into Documents/Roomtone
            const auto song = studio->importPack (toOpen.getFullPathName().toStdString(), songs.getFullPathName().toStdString());
            if (! song.empty()) toOpen = juce::File (song);
        }
        if (! (args.isNotEmpty() && toOpen.existsAsFile() && (toOpen.hasFileExtension ("roomtone") ? studio->openProject (toOpen.getFullPathName().toStdString()) : ! studio->projectPath().empty())))
            studio->newProject (songs.getNonexistentChildFile ("Untitled", ".roomtone", false).getFullPathName().toStdString());
        window = std::make_unique<MainWindow> (*studio);
       #if JUCE_WINDOWS
        offerShortcuts();
       #endif
    }

    // Blenda's sounds ship next to the app ("Sounds"); its sample library is found in the usual places or where
    // the user pointed last time (Menu > Blenda sample library)
    void findSounds()
    {
        auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        for (auto d : { exeDir.getChildFile ("Sounds"), exeDir.getParentDirectory().getChildFile ("Resources/Sounds"),
                        juce::File (ROOMTONE_BLENDA_PRESETS) })
            if (d.isDirectory() && Studio::setSoundsFolder (d.getFullPathName().toStdString()))
                break;
        for (auto d : { exeDir.getChildFile ("Loops"), exeDir.getParentDirectory().getChildFile ("Resources/Loops"), juce::File (ROOMTONE_LOOPS) })
            if (Studio::setLoopsFolder (d.getFullPathName().toStdString()))
                break;
        auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        auto saved = settings().getValue ("blendaLibrary");
        for (auto d : { juce::File::createFileWithoutCheckingPath (saved), docs.getChildFile ("Blenda/Blenda/Blenda Library"),
                        docs.getChildFile ("Blenda/Blenda Library"), docs.getChildFile ("Blenda Library"),
                        exeDir.getChildFile ("Blenda Library") })
            if (d.isDirectory() && Studio::setSampleLibrary (d.getFullPathName().toStdString()))
                break;
        // Roomtone's instruments (made from the sounds its loops are played with) are the only ones listed.
        // Blenda's sounds and Roomtone Sounds still load, so songs that use them keep playing.
        Studio::setListBlendaSounds (false);
        auto rtDocs = docs.getChildFile ("Roomtone");
        for (auto d : { rtDocs.getChildFile ("Roomtone Instruments"), exeDir.getChildFile ("Roomtone Instruments"), exeDir.getChildFile ("Instruments"),
                        exeDir.getParentDirectory().getChildFile ("Resources/Instruments"), juce::File (ROOMTONE_INSTRUMENTS) })
            if (d.getChildFile ("Presets").isDirectory() && Studio::addSoundPack (d.getFullPathName().toStdString(), "Roomtone Instruments"))
                break;
        // Roomtone's transitions (risers, impacts...): in the instruments folder, beside the app, or the build's
        for (auto d : { rtDocs.getChildFile ("Roomtone Instruments/Transitions"), exeDir.getChildFile ("Transitions"),
                        exeDir.getParentDirectory().getChildFile ("Resources/Transitions"), juce::File (ROOMTONE_TRANSITIONS) })
            if (Studio::setTransitionsFolder (d.getFullPathName().toStdString()))
                break;
        unpackInstrumentZips (rtDocs, exeDir);
        // instruments you sample from your own plug-ins (Sample this instrument)
        Studio::setMyInstrumentsFolder (rtDocs.getChildFile ("My Instruments").getFullPathName().toStdString());
        if (rtDocs.getChildFile ("My Instruments/Presets").isDirectory())
            Studio::addSoundPack (rtDocs.getChildFile ("My Instruments").getFullPathName().toStdString(), "My Instruments");
        for (auto d : { exeDir.getChildFile ("Roomtone Sounds"), exeDir.getParentDirectory().getChildFile ("Resources/Roomtone Sounds"),
                        rtDocs.getChildFile ("Roomtone Sounds") })
            if (d.isDirectory() && Studio::addHiddenSoundPack (d.getFullPathName().toStdString()))
                break;
    }

    // Roomtone Instruments comes as zips (Roomtone-Instruments-Part1.zip ...). Put them in Documents/Roomtone (or beside
    // the app, or leave them in Downloads) and Roomtone unpacks them into Documents/Roomtone/Roomtone Instruments by
    // itself, in the background; they're in the sounds list as soon as that's done
    struct Unpacker : juce::Thread
    {
        Unpacker (juce::Array<juce::File> z, juce::File d) : juce::Thread ("Roomtone Instruments"), zips (z), dest (d) {}
        void run() override
        {
            int done = 0; juce::String err;
            for (auto& z : zips)
            {
                juce::ZipFile zip (z);
                if (zip.getNumEntries() == 0) { err << z.getFileName() << " isn't a complete zip (download it again)\n"; continue; }
                auto r = zip.uncompressTo (dest.getParentDirectory(), true);
                if (r.failed()) { err << z.getFileName() << ": " << r.getErrorMessage() << "\n"; continue; }
                dest.getChildFile (".unpacked").appendText (stamp (z) + "\n");
                ++done;
            }
            const auto dir = dest.getFullPathName().toStdString();
            juce::MessageManager::callAsync ([done, err, dir] {
                if (done > 0)
                {
                    Studio::addSoundPack (dir, "Roomtone Instruments");
                    Studio::setTransitionsFolder (dir + "/Transitions");
                }
                juce::AlertWindow::showMessageBoxAsync (err.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                    "Roomtone Instruments",
                    (done > 0 ? juce::String ("Roomtune's instruments are installed (") + juce::String (done) + " part" + (done > 1 ? "s" : "")
                                  + "). They're in the sounds list now (Add track > Instrument, or a track's sound button).\n\n"
                                  "You can delete the zip files now." : juce::String())
                    + (err.isEmpty() ? juce::String() : "\nSome parts didn't unpack:\n" + err));
            });
        }
        static juce::String stamp (const juce::File& z) { return z.getFileName() + " " + juce::String (z.getSize()); }
        juce::Array<juce::File> zips;
        juce::File dest;
    };
    std::unique_ptr<Unpacker> unpacker;

    void unpackInstrumentZips (const juce::File& rtDocs, const juce::File& exeDir)
    {
        auto dest = rtDocs.getChildFile ("Roomtone Instruments");
        const auto have = dest.getChildFile (".unpacked").loadFileAsString();
        juce::Array<juce::File> zips;
        for (auto dir : { rtDocs, exeDir, juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads") })
            for (auto& z : dir.findChildFiles (juce::File::findFiles, false, "Roomtone-Instruments*.zip"))
                if (! have.contains (Unpacker::stamp (z))) zips.add (z);
        if (zips.isEmpty()) return;
        rtDocs.createDirectory();
        unpacker = std::make_unique<Unpacker> (zips, dest);
        unpacker->startThread();
    }

   #if JUCE_WINDOWS
    // the first time Roomtone runs (and after it moves): an icon on the desktop and in the Start menu, if wanted
    void offerShortcuts()
    {
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        if (settings().getValue ("shortcutsFor") == exe.getFullPathName()) return;
        auto desk0 = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Roomtune Studio Suite.lnk");
        if (desk0.existsAsFile())   // already has the icon: point it at this copy, no question
        {
            exe.createShortcut ("Roomtune Studio Suite", desk0);
            auto st0 = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                           .getChildFile ("Microsoft/Windows/Start Menu/Programs/Roomtune Studio Suite.lnk");
            if (st0.existsAsFile()) exe.createShortcut ("Roomtune Studio Suite", st0);
            settings().setValue ("shortcutsFor", exe.getFullPathName());
            settings().saveIfNeeded();
            return;
        }
        settings().setValue ("shortcutsFor", exe.getFullPathName());
        settings().saveIfNeeded();
        auto opts = juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                        .withTitle ("Roomtune Studio Suite")
                        .withMessage ("Put a Roomtune Studio Suite icon on your desktop and in the Start menu?")
                        .withButton ("Yes", 1).withButton ("No thanks", 0);
        juce::AlertWindow::showAsync (opts, [exe] (int r) {
            if (r != 1) return;
            auto desk = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
            auto start = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                             .getChildFile ("Microsoft/Windows/Start Menu/Programs");
            desk.getChildFile ("Roomtone.lnk").deleteFile();    // the icons from before the new name
            start.getChildFile ("Roomtone.lnk").deleteFile();
            exe.createShortcut ("Roomtune Studio Suite", desk.getChildFile ("Roomtune Studio Suite.lnk"));
            if (start.isDirectory()) exe.createShortcut ("Roomtune Studio Suite", start.getChildFile ("Roomtune Studio Suite.lnk"));
        });
    }
   #endif

    static juce::PropertiesFile& settings()
    {
        static juce::PropertiesFile p ([] {
            juce::PropertiesFile::Options o;
            o.applicationName = "Roomtone"; o.filenameSuffix = ".settings"; o.folderName = "Roomtone";
            o.osxLibrarySubFolder = "Application Support";
            return o; }());
        return p;
    }

    void shutdown() override
    {
        if (unpacker) unpacker->stopThread (120000);   // let a half-unpacked part finish
        window.reset();
        studio.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

    void anotherInstanceStarted (const juce::String& args) override
    {
        juce::File f (args.unquoted().trim());
        if (f.existsAsFile() && window)
            if (studio->openProject (f.getFullPathName().toStdString()))
                window->view->resized();
    }

private:
    LookAndFeel laf;
    std::unique_ptr<Studio> studio;
    std::unique_ptr<MainWindow> window;
};

} // namespace roomtone::ui

START_JUCE_APPLICATION (roomtone::ui::App)
