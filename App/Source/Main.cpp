// Roomtone Studio app.
#include "StudioView.h"

namespace roomtone::ui {

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (Studio& st)
        : DocumentWindow ("Roomtone", col::bg, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        view = new StudioView (st);
        setContentOwned (view, true);
        setResizable (true, true);
        setResizeLimits (980, 600, 10000, 10000);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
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
    const juce::String getApplicationName() override { return "Roomtone"; }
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
    }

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
