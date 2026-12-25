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
        auto songs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Roomtone");
        songs.createDirectory();
        auto toOpen = juce::File::createFileWithoutCheckingPath (args.unquoted().trim());
        if (! (args.isNotEmpty() && toOpen.existsAsFile() && studio->openProject (toOpen.getFullPathName().toStdString())))
            studio->newProject (songs.getNonexistentChildFile ("Untitled", ".roomtone", false).getFullPathName().toStdString());
        window = std::make_unique<MainWindow> (*studio);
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
