#include "ColdRockMidiLearn.h"

using namespace juce;

namespace crs
{
MidiLearn::MidiLearn (AudioProcessor& p) : proc (p)
{
    for (auto& c : ccToParam) c.store (-1);
    for (auto* prm : proc.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp != proc.getBypassParameter() && rp->getParameterID() != "bypass") params.push_back (rp);
    for (int cc : { 0, 6, 32, 38, 96, 97, 98, 99, 100, 101 }) reserved[cc] = true;   // bank select, data entry, RPN / NRPN
    for (int cc = 120; cc <= 127; ++cc) reserved[cc] = true;                         // channel mode messages
}

void MidiLearn::reserve (int cc)
{
    if (cc < 0 || cc > 127) return;
    reserved[cc] = true;
    const int old = ccToParam[cc].exchange (-1);
    if (old >= 0) { recount(); ++revisionCounter; }
}

int MidiLearn::indexOf (const String& id) const
{
    for (size_t i = 0; i < params.size(); ++i)
        if (params[i]->getParameterID() == id) return (int) i;
    return -1;
}

void MidiLearn::recount() noexcept
{
    int n = 0;
    for (auto& c : ccToParam) n += c.load() >= 0 ? 1 : 0;
    mapped.store (n);
}

void MidiLearn::bindIndex (int paramIdx, int cc) noexcept
{
    for (auto& c : ccToParam) if (c.load() == paramIdx) c.store (-1);   // one CC per parameter
    ccToParam[cc].store (paramIdx);                                      // and a CC that was taken moves here
    recount();
    ++revisionCounter;
}

bool MidiLearn::bind (const String& id, int cc)
{
    const int i = indexOf (id);
    if (i < 0 || isReserved (cc)) return false;
    bindIndex (i, cc);
    return true;
}

void MidiLearn::startLearn (const String& id)
{
    learnIdx.store (indexOf (id));
    ++revisionCounter;
}

String MidiLearn::learningID() const
{
    const int i = learnIdx.load();
    return i >= 0 && i < (int) params.size() ? params[(size_t) i]->getParameterID() : String();
}

int MidiLearn::ccFor (const String& id) const
{
    const int i = indexOf (id);
    if (i < 0) return -1;
    for (int cc = 0; cc < 128; ++cc) if (ccToParam[cc].load() == i) return cc;
    return -1;
}

void MidiLearn::forget (const String& id)
{
    const int i = indexOf (id);
    if (i < 0) return;
    for (auto& c : ccToParam) if (c.load() == i) c.store (-1);
    recount();
    ++revisionCounter;
}

void MidiLearn::clearAll()
{
    for (auto& c : ccToParam) c.store (-1);
    learnIdx.store (-1);
    recount();
    ++revisionCounter;
}

void MidiLearn::process (const MidiBuffer& midi)
{
    if (! enabled || (mapped.load (std::memory_order_relaxed) == 0 && learnIdx.load (std::memory_order_relaxed) < 0)) return;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber();
        if (isReserved (cc)) continue;
        const int li = learnIdx.load();
        if (li >= 0 && li < (int) params.size())
        {
            learnIdx.store (-1);
            bindIndex (li, cc);
        }
        const int pi = ccToParam[cc].load();
        if (pi < 0 || pi >= (int) params.size()) continue;
        auto* p = params[(size_t) pi];
        const float norm = (float) m.getControllerValue() / 127.0f;
        if (std::abs (norm - p->getValue()) > 1.0e-6f) p->setValueNotifyingHost (norm);   // the host sees it; smoothing applies
    }
}

void MidiLearn::saveTo (ValueTree& state) const
{
    if (mapped.load() == 0) return;
    ValueTree t ("CRS_MIDI");
    for (int cc = 0; cc < 128; ++cc)
    {
        const int pi = ccToParam[cc].load();
        if (pi < 0 || pi >= (int) params.size()) continue;
        ValueTree n ("CC");
        n.setProperty ("cc", cc, nullptr);
        n.setProperty ("id", params[(size_t) pi]->getParameterID(), nullptr);
        t.appendChild (n, nullptr);
    }
    state.appendChild (t, nullptr);
}

void MidiLearn::loadFrom (ValueTree& state)
{
    learnIdx.store (-1);
    for (auto& c : ccToParam) c.store (-1);
    const auto t = state.getChildWithName ("CRS_MIDI");
    if (t.isValid())
    {
        for (const auto& n : t)
            if (n.hasType ("CC"))
            {
                const int cc = (int) n.getProperty ("cc", -1);
                const int i = indexOf (n.getProperty ("id", String()).toString());
                if (i >= 0 && ! isReserved (cc)) { for (auto& c : ccToParam) if (c.load() == i) c.store (-1); ccToParam[cc].store (i); }
            }
        state.removeChild (t, nullptr);
    }
    recount();
    ++revisionCounter;
}
} // namespace crs
