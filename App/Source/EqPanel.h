// The track EQ panel: live spectrum, the curve, six draggable band nodes, and the selected band's settings.
#pragma once
#include "StudioView.h"
#include <juce_dsp/juce_dsp.h>

namespace roomtone::ui {

class EqGraph : public juce::Component, private juce::Timer
{
public:
    EqGraph (View&, int track);
    ~EqGraph() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverX = -1; repaint(); }
    int selected = 2;
    std::function<void()> selectionChanged, bandChanged;
    double range = 18;   // dB shown above and below 0
private:
    void timerCallback() override;
    float fToX (double f) const;
    double xToF (float x) const;
    float dbToY (double db) const;
    double yToDb (float y) const;
    juce::Point<float> nodePos (int band) const;
    int nodeAt (juce::Point<float>) const;
    bool usesGain (const fx::EqBand&) const;
    View& view;
    int track;
    int dragging = -1;
    fx::EqBand dragStartBand;
    juce::Point<float> dragStartPos;
    float hoverX = -1;
    static constexpr int kFft = 4096;
    juce::dsp::FFT fft { 12 };
    std::vector<float> audio = std::vector<float> (kFft), work = std::vector<float> (kFft * 2), window;
    std::vector<float> spectrumDb;   // per pixel column
    double sampleRate = 48000;
};

class EqPanel : public juce::Component
{
public:
    EqPanel (View&, int track);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void setEmbedded() { close.setVisible (false); flatOnly = true; resized(); }
    int track;
    std::function<void()> onClose;
private:
    void apply();
    View& view;
    EqGraph graph;
    juce::Label title;
    juce::TextButton close { "Close" }, on { "On" }, dynamic { "Dynamic" }, flat { "Reset EQ" };
    juce::ComboBox shape, slope, place;
    juce::Slider freq { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow },
                 gain { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow },
                 q    { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow },
                 thresh { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow },
                 range  { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label freqL, gainL, qL, threshL, rangeL;
    bool updating = false;
    bool flatOnly = false;
};

juce::Colour bandColour (int band);

} // namespace roomtone::ui
