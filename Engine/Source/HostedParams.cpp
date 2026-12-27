#include "HostedParams.h"

namespace roomtone {

namespace {
    thread_local bool settingFromRoomtone = false;   // our own setValue calls don't echo back as knob moves
}

HostedParam::HostedParam (const juce::String& id, const juce::String& name, tracktion::AutomatableEditItem& owner,
                          juce::AudioProcessorParameter& p)
    : AutomatableParameter (id, name, owner, { 0.0f, 1.0f }), param (&p)
{
    setParameter (p.getValue(), juce::dontSendNotification);
    p.addListener (this);
}

HostedParam::~HostedParam()
{
    detach();
    notifyListenersOfDeletion();
}

void HostedParam::detach()
{
    cancelPendingUpdate();
    if (auto* p = param.exchange (nullptr)) p->removeListener (this);
}

void HostedParam::parameterChanged (float v, bool byAutomation)
{
    auto* p = param.load();
    if (p == nullptr || std::abs (p->getValue() - v) < 1.0e-6f) return;
    (void) byAutomation;
    const juce::ScopedValueSetter<bool> s (settingFromRoomtone, true);
    p->setValue (v);
}

void HostedParam::parameterValueChanged (int, float v)
{
    if (settingFromRoomtone) return;
    pending = v;
    triggerAsyncUpdate();
}

void HostedParam::parameterGestureChanged (int, bool starting)
{
    ++(starting ? gestureStarts : gestureEnds);
    triggerAsyncUpdate();
}

void HostedParam::handleAsyncUpdate()
{
    if (gestureStarts.exchange (0) > 0 && ! inGesture) { inGesture = true; parameterChangeGestureBegin(); }
    const float v = pending.exchange (-1.f);
    if (v >= 0.f && std::abs (v - getCurrentValue()) > 1.0e-6f)
        setParameter (v, juce::sendNotification);   // writes automation while playing, if writing is on
    if (gestureEnds.exchange (0) > 0 && inGesture) { inGesture = false; parameterChangeGestureEnd(); }
}

std::vector<tracktion::AutomatableParameter::Ptr> makeHostedParams (tracktion::AutomatableEditItem& owner, juce::AudioProcessor& proc,
                                                                     const juce::String& prefix)
{
    std::vector<tracktion::AutomatableParameter::Ptr> out;
    auto& ps = proc.getParameters();
    for (int i = 0; i < ps.size(); ++i)
    {
        auto* p = ps[i];
        if (! p->isAutomatable()) continue;
        juce::String id = "h" + prefix;
        if (auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)) id << wid->paramID;
        else id << i;
        if (owner.getAutomatableParameterByID (id) != nullptr) continue;
        out.push_back (new HostedParam (id, p->getName (64), owner, *p));
    }
    return out;
}

void removeHostedParams (tracktion::AutomatableEditItem& owner, const juce::String& prefix)
{
    std::vector<tracktion::AutomatableParameter*> gone;
    for (int i = 0; i < owner.getNumAutomatableParameters(); ++i)
        if (auto* hp = dynamic_cast<HostedParam*> (owner.getAutomatableParameter (i).get()))
            if (hp->paramID.startsWith ("h" + prefix)) { hp->detach(); gone.push_back (hp); }
    for (auto* p : gone) owner.deleteParameter (p);
}

} // namespace roomtone
