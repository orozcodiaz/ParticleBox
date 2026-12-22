#include "ColdRockFeatures.h"

using namespace juce;

namespace crs
{
struct Extras::Change : public UndoableAction
{
    Change (Extras& x, Snapshot from, Snapshot to) : owner (x), a (std::move (from)), b (std::move (to)) {}
    bool perform() override { if (first) { first = false; return true; } owner.apply (b); return true; }   // already applied
    bool undo() override { owner.apply (a); return true; }
    int getSizeInUnits() override { return 4 + (int) b.values.size(); }
    Extras& owner;
    Snapshot a, b;
    bool first = true;
};

Extras::Extras (AudioProcessor& p) : proc (p)
{
    for (auto* prm : proc.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
        {
            rp->addListener (this);
            if (rp != proc.getBypassParameter() && rp->getParameterID() != "bypass") params.push_back (rp);
        }
}

Extras::~Extras()
{
    cancelPendingUpdate();
    for (auto* prm : proc.getParameters()) prm->removeListener (this);
}

float Extras::snapScale (float s)
{
    for (float v : { 0.75f, 1.0f, 1.25f, 1.5f }) if (std::abs (s - v) < 0.06f) return v;
    return 1.0f;
}

Snapshot Extras::capture() const
{
    Snapshot s;
    for (auto* rp : params) s.values[rp->getParameterID()] = rp->convertFrom0to1 (rp->getValue());
    s.program = getProgram ? getProgram() : 0;
    s.name = getName ? getName() : String();
    s.valid = true;
    return s;
}

void Extras::apply (const Snapshot& s)
{
    if (! s.valid) return;
    const ScopedValueSetter<bool> svs (applying, true);
    for (auto* rp : params)
    {
        const auto it = s.values.find (rp->getParameterID());
        if (it == s.values.end()) continue;
        const float norm = jlimit (0.0f, 1.0f, rp->convertTo0to1 (it->second));
        if (std::abs (norm - rp->getValue()) < 1.0e-7f) continue;
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (norm);
        rp->endChangeGesture();
    }
    if (setProgramAndName) setProgramAndName (s.program, s.name);
}

void Extras::commit (const Snapshot& from)
{
    auto to = capture();
    Snapshot a, b;   // keep only what changed, so undo never fights host automation of other parameters
    for (auto& [id, v] : to.values)
    {
        const auto it = from.values.find (id);
        if (it != from.values.end() && std::abs (it->second - v) > 1.0e-6f * jmax (1.0f, std::abs (v)))
        { a.values[id] = it->second; b.values[id] = v; }
    }
    if (a.values.empty() && from.program == to.program && from.name == to.name) return;
    a.program = from.program; a.name = from.name; a.valid = true;
    b.program = to.program;   b.name = to.name;   b.valid = true;
    undo.beginNewTransaction();
    undo.perform (new Change (*this, std::move (a), std::move (b)));
}

void Extras::applyUndoable (const Snapshot& s)
{
    if (pending) { cancelPendingUpdate(); handleAsyncUpdate(); }
    const auto from = capture();
    apply (s);
    commit (from);
}

void Extras::parameterGestureChanged (int, bool starting)
{
    // Only faceplate gestures (message thread) are recorded. Several gestures in one go (a preset recall, an import)
    // become one step: the step is closed on the next message loop after the last gesture ended.
    if (applying || suppress.load() || ! MessageManager::existsAndIsCurrentThread()) return;
    if (starting && ! pending) { before = capture(); pending = true; }
    if (! starting && pending) triggerAsyncUpdate();
}

void Extras::aboutToChange()
{
    if (applying || suppress.load() || ! MessageManager::existsAndIsCurrentThread()) return;
    if (! pending) { before = capture(); pending = true; }
    triggerAsyncUpdate();
}

void Extras::handleAsyncUpdate()
{
    if (suppress.exchange (false)) { clearHistory(); return; }
    if (! pending) return;
    pending = false;
    commit (before);
}

void Extras::doUndo()
{
    if (pending) { cancelPendingUpdate(); handleAsyncUpdate(); }
    undo.undo();
}

void Extras::doRedo()
{
    if (pending) { cancelPendingUpdate(); handleAsyncUpdate(); }
    undo.redo();
}

void Extras::selectSlot (int slot)
{
    slot = jlimit (0, 1, slot);
    if (slot == active) return;
    slots[active] = capture();
    active = slot;
    if (! slots[slot].valid) slots[slot] = slots[1 - slot];   // first visit: B starts as a copy of A
    else applyUndoable (slots[slot]);
}

void Extras::copyToOtherSlot()
{
    slots[1 - active] = capture();
}

ValueTree Extras::slotToTree (const Snapshot& s, int index)
{
    ValueTree t ("SLOT");
    t.setProperty ("index", index, nullptr);
    t.setProperty ("program", s.program, nullptr);
    t.setProperty ("name", s.name, nullptr);
    for (auto& [id, v] : s.values)
    {
        ValueTree p ("P");
        p.setProperty ("id", id, nullptr);
        p.setProperty ("v", v, nullptr);
        t.appendChild (p, nullptr);
    }
    return t;
}

Snapshot Extras::slotFromTree (const ValueTree& t)
{
    Snapshot s;
    s.program = (int) t.getProperty ("program", 0);
    s.name = t.getProperty ("name", String()).toString();
    for (const auto& p : t)
        if (p.hasType ("P") && p.hasProperty ("id"))
        {
            const float v = (float) (double) p.getProperty ("v", 0.0);
            if (std::isfinite (v)) s.values[p["id"].toString()] = v;
        }
    s.valid = ! s.values.empty();
    return s;
}

void Extras::saveTo (ValueTree& state) const
{
    ValueTree x ("CRIO_EXTRAS");
    x.setProperty ("uiScale", uiScale.load(), nullptr);
    x.setProperty ("softClip", softClip.load(), nullptr);
    x.setProperty ("abSlot", active, nullptr);
    for (int i = 0; i < 2; ++i)
        if (i != active && slots[i].valid) x.appendChild (slotToTree (slots[i], i), nullptr);   // the active slot is the live sound
    state.appendChild (x, nullptr);
}

void Extras::loadFrom (ValueTree& state)
{
    const auto x = state.getChildWithName ("CRIO_EXTRAS");
    if (x.isValid())
    {
        uiScale.store (snapScale ((float) (double) x.getProperty ("uiScale", 1.0)));
        softClip.store ((bool) x.getProperty ("softClip", false));
        active = jlimit (0, 1, (int) x.getProperty ("abSlot", 0));
        slots[0] = slots[1] = Snapshot();
        for (const auto& c : x)
            if (c.hasType ("SLOT")) slots[jlimit (0, 1, (int) c.getProperty ("index", 0))] = slotFromTree (c);
        state.removeChild (x, nullptr);
    }
    else
    {
        // sessions saved before these features: everything as it always was
        softClip.store (false);
        active = 0;
        slots[0] = slots[1] = Snapshot();
    }
    // restoring a session is not an edit: ignore the gestures it causes and start a fresh undo history
    suppress.store (true);
    triggerAsyncUpdate();
}

static File presetFolderFor (const String& product)
{
   #if JUCE_WINDOWS
    // Windows: %APPDATA%\Cold Rock Software\<Plugin>\Presets
    return File::getSpecialLocation (File::userApplicationDataDirectory)
             .getChildFile ("Cold Rock Software").getChildFile (product).getChildFile ("Presets");
   #elif JUCE_LINUX
    // Linux: $XDG_CONFIG_HOME/ColdRockSoftware/<Plugin>/Presets (~/.config when XDG_CONFIG_HOME is not set)
    return File::getSpecialLocation (File::userApplicationDataDirectory)
             .getChildFile ("ColdRockSoftware").getChildFile (product).getChildFile ("Presets");
   #else
    return File::getSpecialLocation (File::userHomeDirectory)
             .getChildFile ("Library/Audio/Presets/Cold Rock Software").getChildFile (product);
   #endif
}

File Extras::userPresetFolder (const String& product)
{
    const auto folder = presetFolderFor (product);
    if (! folder.exists())   // first start after the rename: take over the presets saved under the old name
        if (const auto old = legacyProductName (product); old.isNotEmpty())
            if (const auto oldFolder = presetFolderFor (old); oldFolder.isDirectory())
            {
                folder.getParentDirectory().createDirectory();
                if (! oldFolder.moveFileTo (folder)) oldFolder.copyDirectoryTo (folder);
            }
    return folder;
}

Array<File> Extras::userPresets (const String& product)
{
    auto files = userPresetFolder (product).findChildFiles (File::findFiles, false, "*.json");
    std::sort (files.begin(), files.end(), [] (const File& a, const File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    return files;
}
} // namespace crs
