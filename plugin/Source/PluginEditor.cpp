#include "PluginEditor.h"

using namespace NmwStyle;
using namespace NmwParams;
using Kind = NmwSegments::Kind;

namespace
{
    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& labelFont() { static const juce::Font f = font (9.5f, false, 1.0f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (9.5f, true, 1.4f); return f; }

    // ---- layout (panel units, from the approved draft)
    constexpr float kRowX = 128.0f, kRowW = 740.0f, kRowH = 146.0f;
    constexpr float kRowY[nmw::kNumStages] = { 66.0f, 238.0f, 410.0f };
    constexpr float kLane = 34.0f, kLoop = 64.0f, kKnobY = 98.0f, kLabelY = 127.0f, kValueDY = 13.0f, kTap = kKnobY - 17.5f;
    constexpr float kMemX = 198.0f, kMemW = 248.0f, kBoxY = 14.0f, kBoxH = 40.0f, kLightsX = 604.0f, kLightsW = 100.0f;
    // where the lines run inside a stage: Link's way in, the sum in front of the delay, and the four taps behind it
    constexpr float kLinkIn = 118.0f, kLinkOut = 142.0f, kSum = 180.0f, kFbOut = 446.0f, kFbIn = 470.0f, kBackOut = 510.0f, kBackIn = 534.0f, kOutTap = 572.0f;
    constexpr float kLinkLane = 8.0f, kBackLane = 17.0f;                     // below a stage's frame
    constexpr float kInBus = 96.0f, kOutBus = 900.0f, kLeftWay = 119.5f, kRightWay = 877.0f, kTopWay = kRowY[0] - 11.0f;
    constexpr float kInNodeX = 38.0f, kInNodeY = 528.0f, kDryTap = 66.0f, kDry = 581.0f;
    constexpr float kPathLightX[nmw::Engine::kNumPaths] = { 91.0f, 158.0f, 487.5f, 551.0f };
    constexpr float kBottomY = 590.0f, kBottomH = 112.0f, kBottomKnob = 637.0f, kBottomLabel = 666.0f;
    constexpr float kLfoX[2] = { 394.0f, 566.0f }, kLfoLamp = 45.0f, kFollowX = 740.0f, kFollowLampX = 814.0f, kMoveTitleY = 612.0f, kMoveLampY = 608.6f;
    constexpr float kPresetX = 917.0f, kOutX = 944.0f, kOutY = 372.0f, kMixY = 474.0f;

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, float w = 0.9f, float alpha = 1.0f)
    {
        juce::Path p;
        bool first = true;
        for (auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        g.setColour (gold().withMultipliedAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }

    // A flow line: it hops over the lines it only crosses, and small arrows show which way the sound goes.
    struct Arrow { float x, y; char way; };
    void flow (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, std::initializer_list<juce::Point<float>> hops = {}, std::initializer_list<Arrow> arrows = {})
    {
        constexpr float r = 3.2f, half = juce::MathConstants<float>::halfPi;
        juce::Path p;
        juce::Point<float> last;
        bool first = true;
        for (auto q : pts)
        {
            if (first) { p.startNewSubPath (q); last = q; first = false; continue; }
            const bool across = std::fabs (last.y - q.y) < 0.01f, forward = across ? q.x > last.x : q.y > last.y;
            std::vector<juce::Point<float>> on;
            for (auto h : hops)
                if (across ? (std::fabs (h.y - q.y) < 0.01f && h.x > std::min (last.x, q.x) && h.x < std::max (last.x, q.x))
                           : (std::fabs (h.x - q.x) < 0.01f && h.y > std::min (last.y, q.y) && h.y < std::max (last.y, q.y))) on.push_back (h);
            std::sort (on.begin(), on.end(), [&] (auto a, auto b) { return last.getDistanceFrom (a) < last.getDistanceFrom (b); });
            for (auto h : on)
            {
                const float s = forward ? 1.0f : -1.0f;
                p.lineTo (across ? h.translated (-s * r, 0.0f) : h.translated (0.0f, -s * r));
                if (across) p.addCentredArc (h.x, h.y, r, r, 0.0f, -s * half, s * half);                                  // over the top
                else        p.addCentredArc (h.x, h.y, r, r, 0.0f, forward ? 0.0f : 2.0f * half, forward ? 2.0f * half : 0.0f);   // round the right
            }
            p.lineTo (q);
            last = q;
        }
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        for (auto a : arrows)
        {
            const float dx = a.way == 'r' ? 1.0f : (a.way == 'l' ? -1.0f : 0.0f), dy = a.way == 'd' ? 1.0f : (a.way == 'u' ? -1.0f : 0.0f);
            juce::Path t;
            t.addTriangle (a.x + 3.4f * dx, a.y + 3.4f * dy, a.x - 2.2f * dx - 2.4f * dy, a.y - 2.2f * dy - 2.4f * dx, a.x - 2.2f * dx + 2.4f * dy, a.y - 2.2f * dy + 2.4f * dx);
            g.fillPath (t);
        }
    }
    void node (juce::Graphics& g, float x, float y, float r = 2.4f)
    {
        g.setColour (panel());
        g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        g.setColour (gold());
        g.drawEllipse (x - r, y - r, 2.0f * r, 2.0f * r, 0.9f);
    }
    void box (juce::Graphics& g, float x, float y, float w, float h)
    {
        g.setColour (panel());
        g.fillRoundedRectangle (x, y, w, h, 5.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 5.0f, 0.8f);
    }
    // Level lights: 3 dB each, the top one lights at -3 dB.
    int lit (float level, int n)
    {
        const float db = 20.0f * std::log10 (std::max (1.0e-6f, level));
        return juce::jlimit (0, n, (int) std::floor (db / 3.0f) + n + 1);
    }
    // A group of little lights is collected and drawn in two strokes, the lit and the unlit ones (their corners just rounded).
    struct Lights
    {
        juce::RectangleList<float> on, off;
        void add (float x, float y, float w, float h, bool lit)
        {
            constexpr float c = 0.5f;
            auto& l = lit ? on : off;
            l.addWithoutMerging ({ x + c, y, w - 2.0f * c, h });
            l.addWithoutMerging ({ x, y + c, c, h - 2.0f * c });
            l.addWithoutMerging ({ x + w - c, y + c, c, h - 2.0f * c });
        }
        void draw (juce::Graphics& g)
        {
            g.setColour (text().withAlpha (0.75f)); g.fillRectList (on);
            g.setColour (faint().withAlpha (0.5f)); g.fillRectList (off);
            on.clear(); off.clear();
        }
    };
    const char* const kEventWords[] = { "", "SLIP", "STALL", "ZIPPER", "STUTTER" };             // in the order of Chip::Event
}

int NoMoreWaitingPanel::pathLights (float level)
{
    const float db = 20.0f * std::log10 (std::max (1.0e-6f, level));
    int n = 0;
    for (float t : { -42.0f, -32.0f, -23.0f, -15.0f, -8.0f }) if (db >= t) ++n;
    return n;
}

// ================================================================================================ the controls

const std::vector<NoMoreWaitingPanel::KnobInfo>& NoMoreWaitingPanel::knobInfo()
{
    static const std::vector<KnobInfo> k = []
    {
        std::vector<KnobInfo> v;
        static const char* const backTo[nmw::kNumStages] = { "BACK TO 3", "BACK TO 1", "BACK TO 2" };
        for (int s = 0; s < nmw::kNumStages; ++s)
        {
            const float x = kRowX, y = kRowY[s] + kKnobY, l = kRowY[s] + kLabelY;
            const auto& id = stage[s];
            v.push_back ({ id[In],       x + 62.0f,  y,        21.0f, "IN",       false, l, 60.0f, s });
            v.push_back ({ id[Link],     x + 130.0f, y,        21.0f, "LINK",     false, l, 60.0f, s });
            v.push_back ({ id[Delay],    x + 232.0f, y,        23.0f, "DELAY",    false, l, 60.0f, s });
            v.push_back ({ id[Move],     x + 292.0f, y + 4.0f, 15.0f, "MOVE",     true,  l, 52.0f, s });
            v.push_back ({ id[Feedback], x + 458.0f, y,        21.0f, "FEEDBACK", false, l, 60.0f, s });
            v.push_back ({ id[Back],     x + 522.0f, y,        21.0f, backTo[s],  false, l, 60.0f, s });
            v.push_back ({ id[Level],    x + 632.0f, y,        21.0f, "LEVEL",    false, l, 60.0f, s });
            v.push_back ({ id[Pan],      x + 694.0f, y,        21.0f, "PAN",      true,  l, 60.0f, s });
        }
        v.push_back ({ breakdown, 222.0f, kBottomKnob, 23.0f, "BREAKDOWN", false, kBottomLabel, 62.0f, -1 });
        v.push_back ({ lag,       312.0f, kBottomKnob, 23.0f, "LAG",       false, kBottomLabel, 60.0f, -1 });
        for (int i = 0; i < 2; ++i)
        {
            v.push_back ({ lfoRate[i],   kLfoX[i] + 16.0f,  kBottomKnob + 2.0f, 16.0f, "RATE",   false, kBottomLabel, 48.0f, -1 });
            v.push_back ({ lfoSpread[i], kLfoX[i] + 140.0f, kBottomKnob + 2.0f, 16.0f, "SPREAD", false, kBottomLabel, 44.0f, -1 });
        }
        v.push_back ({ followGain,  757.0f, kBottomKnob + 2.0f, 16.0f, "GAIN",  false, kBottomLabel, 48.0f, -1 });
        v.push_back ({ followSpeed, 809.0f, kBottomKnob + 2.0f, 16.0f, "SPEED", false, kBottomLabel, 48.0f, -1 });
        v.push_back ({ out, kOutX, kOutY, 22.0f, "OUT", false, 402.0f, 60.0f, -1 });
        v.push_back ({ mix, kOutX, kMixY, 22.0f, "MIX", false, 504.0f, 60.0f, -1 });
        return v;
    }();
    return k;
}

NoMoreWaitingPanel::NoMoreWaitingPanel (NoMoreWaitingAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    shown = proc.readParams();

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom
    {
        juce::StringArray zooms;
        for (float z : NoMoreWaitingAudioProcessor::kZooms) zooms.add (juce::String (juce::roundToInt (z * 100.0f)) + "%");
        menus.push_back (std::make_unique<NmwMenu> ("ZOOM", zooms));
        zoomMenu = menus.back().get();
        for (int i = 0; i < zooms.size(); ++i) zoomMenu->addItem ("Zoom " + zooms[i], i + 1);
        zoomMenu->setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        zoomMenu->setBounds (882, 15, 104, 20);
        zoomMenu->setComponentID ("zoom");
        zoomMenu->onChange = [this]
        {
            const int z = zoomMenu->getSelectedId() - 1;
            if (z >= 0 && onZoomChosen) onZoomChosen (z);
        };
        addAndMakeVisible (*zoomMenu);
    }

    for (const auto& k : knobInfo())
    {
        knobs.push_back (std::make_unique<NmwKnob> (proc.getValueTreeState(), k.id));
        auto& s = *knobs.back();
        const int d = juce::roundToInt (k.r * 2.0f);
        s.setBounds (juce::roundToInt (k.x - k.r), juce::roundToInt (k.y - k.r), d, d);
        s.setComponentID (k.id);
        addAndMakeVisible (s);
    }

    menuFor (feed, "", { "SUM", "SPLIT" }, { 20, 325, 64, 18 });
    for (int i = 0; i < nmw::kNumStages; ++i)
    {
        const int x = (int) kRowX, y = (int) kRowY[i];
        const auto& id = stage[i];
        const juce::String before (nmw::stageBefore (i) + 1);
        option (id[Linked], "FROM " + before, { x + 10, y + 9, 72, 18 });
        menuFor (id[Source], "", { "OFF", "LFO 1", "LFO 2", "FOLLOW", "STAGE " + before }, { x + 318, y + 82, 84, 18 });
        option (id[Sync], "SYNC", { x + 318, y + 105, 58, 18 });
    }

    option (keepGoing, "KEEP GOING", { 24, 611, 108, 18 });
    const juce::StringArray shapes { "SINE", "TRIANGLE", "SAW UP", "SAW DN", "SQUARE", "RND STEP", "RND SMTH" };
    for (int i = 0; i < 2; ++i)
    {
        menuFor (lfoShape[i], "", shapes, { (int) kLfoX[i] + 40, 621, 80, 17 }, true);
        option (lfoSync[i], "SYNC", { (int) kLfoX[i] + 40, 639, 58, 18 });
    }

    // Presets: Logic's preset menu has the same list
    {
        juce::StringArray shortNames;
        for (const auto& info : nmw::presets::kInfo) shortNames.add (info.shortName);
        menus.push_back (std::make_unique<NmwMenu> ("", shortNames));
        presetMenu = menus.back().get();
        for (int i = 0; i < nmw::presets::kNumPresets; ++i) presetMenu->addItem (nmw::presets::kInfo[i].name, i + 1);
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetMenu->setBounds (858, 616, 118, 20);
        presetMenu->setComponentID ("preset");
        presetMenu->onChange = [this]
        {
            const int i = presetMenu->getSelectedId() - 1;
            if (i < 0) return;
            proc.setCurrentProgram (i);
            proc.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
        };
        addAndMakeVisible (*presetMenu);
    }

    timerCallback();
    startTimerHz (30);
}

NoMoreWaitingPanel::~NoMoreWaitingPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void NoMoreWaitingPanel::option (const char* id, const juce::String& label, juce::Rectangle<int> r)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<NmwSegments> (*prm, juce::StringArray { label }, Kind::Option, 9.5f));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
}

NmwMenu& NoMoreWaitingPanel::menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r, bool compact)
{
    menus.push_back (std::make_unique<NmwMenu> (prefix, std::move (shortNames), compact));
    auto& m = *menus.back();
    m.bind (proc.getValueTreeState(), id);
    m.setBounds (r);
    addAndMakeVisible (m);
    return m;
}

std::vector<NmwMenu*> NoMoreWaitingPanel::getMenus()
{
    std::vector<NmwMenu*> v;
    for (auto& m : menus) v.push_back (m.get());
    return v;
}

void NoMoreWaitingPanel::setLive (const char* id, bool live)
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) { if (c->isEnabled() != live) c->setEnabled (live); return; }     // drawn dimmed by itself
}

bool NoMoreWaitingPanel::isLive (const char* id) const
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) return c->isEnabled();
    return true;
}

const std::vector<juce::Rectangle<int>>& NoMoreWaitingPanel::liveAreas()
{
    static const std::vector<juce::Rectangle<int>> areas = []
    {
        std::vector<juce::Rectangle<int>> a;
        for (float y : kRowY)
        {
            const int x = (int) kRowX, t = (int) y;
            a.push_back ({ x + (int) kMemX, t + (int) kBoxY, (int) kMemW, (int) kBoxH });         // the sound in the delay, its time
            a.push_back ({ x + (int) kLightsX, t + 24, (int) kLightsW, 20 });                     // the stage's level
            for (float px : kPathLightX) a.push_back ({ x + (int) px - 1, t + 80, 8, 37 });       // how much goes through each path
        }
        a.push_back ({ 28, 434, 20, 82 });                         // the input lights
        a.push_back ({ 928, 118, 32, 132 });                       // the output lights
        for (float x : kLfoX) a.push_back ({ (int) (x + kLfoLamp) - 7, 601, 15, 15 });
        a.push_back ({ (int) kFollowLampX - 7, 601, 15, 15 });
        return a;
    }();
    return areas;
}

juce::Rectangle<int> NoMoreWaitingPanel::valueArea (const KnobInfo& k)
{
    return juce::Rectangle<float> (k.x - 0.5f * k.room, k.labelY + kValueDY - 9.5f, k.room, 12.5f).getSmallestIntegerContainer();
}

void NoMoreWaitingPanel::timerCallback()
{
    shown = proc.readParams();

    // Controls that do nothing at the moment are dimmed.
    for (auto& u : used) u = false;
    unsigned links = 0u;
    for (int i = 0; i < nmw::kNumStages; ++i)
    {
        const auto& s = shown.stage[i];
        setLive (stage[i][Link], s.linked);
        setLive (stage[i][Move], s.source != nmw::MoveOff);
        used[s.source] = true;
        if (s.linked) links |= 1u << i;
    }
    for (int k = 0; k < 2; ++k)
        for (const char* id : { lfoRate[k], lfoShape[k], lfoSync[k], lfoSpread[k] }) setLive (id, used[nmw::MoveLfo1 + k]);
    for (const char* id : { followGain, followSpeed }) setLive (id, used[nmw::MoveFollow]);

    // The fixed artwork is drawn again only when something in it changes: what is dimmed, or which lines there are.
    unsigned state = links | (shown.keepGoing ? 8u : 0u), bit = 16u;
    for (const auto& k : knobs) { if (k->isEnabled()) state ^= bit * 2654435761u; bit = bit * 31u + 7u; }
    if (state != artworkState) { artworkState = state; backdrop.repaint(); }

    // the preset chosen (also from Logic's own preset menu)
    if (presetMenu != nullptr && presetMenu->getSelectedId() != proc.getCurrentProgram() + 1)
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    for (const auto& r : liveAreas()) repaint (r);
    // The values and the preset's line are drawn again only when they change.
    const auto& info = knobInfo();
    values.resize (info.size());
    for (size_t i = 0; i < info.size(); ++i)
    {
        const auto t = valueText (info[i]);
        const bool liveNow = knobs[i]->isEnabled();
        if (t != values[i].text || liveNow != values[i].live) { values[i] = { t, liveNow }; repaint (valueArea (info[i])); }
    }
    if (presetShown != proc.getCurrentProgram()) { presetShown = proc.getCurrentProgram(); repaint (presetLineArea()); }
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void NoMoreWaitingPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "NO MORE WAITING", titleFont(), 504.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (260.0f, 24.6f, ornamentLeftEnd - 260.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 740.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (258.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (738.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);

    // ---- the flow lines (true connections only: a stage that is cut loose has no line from the stage before)
    const float x = kRowX;
    const bool ring = shown.stage[0].linked;                               // the way from stage 3 round to stage 1
    auto lane = [] (int s) { return kRowY[s] + kLane; };
    auto below = [] (int s) { return kRowY[s] + kRowH; };

    // the track into every stage's In, and past them to Mix
    {
        const std::initializer_list<juce::Point<float>> none {};
        const float y0 = kRowY[0] + kKnobY;
        flow (g, { { kInNodeX, kInNodeY }, { kInBus, kInNodeY }, { kInBus, y0 }, { x + 41.0f, y0 } },
              ring ? std::initializer_list<juce::Point<float>> { { kLeftWay, y0 } } : none, { { x + 36.0f, y0, 'r' } });
        for (int s = 1; s < nmw::kNumStages; ++s)
        {
            const float y = kRowY[s] + kKnobY;
            if (ring) flow (g, { { kInBus, y }, { x + 41.0f, y } }, { { kLeftWay, y } }, { { x + 36.0f, y, 'r' } });
            else      flow (g, { { kInBus, y }, { x + 41.0f, y } }, {}, { { x + 36.0f, y, 'r' } });
            node (g, kInBus, y);
        }
        flow (g, { { kDryTap, kInNodeY }, { kDryTap, kDry }, { kOutBus, kDry }, { kOutBus, kMixY + 6.0f }, { kOutX - 22.0f, kMixY + 6.0f } }, {}, { { 480.0f, kDry, 'r' } });
        node (g, kDryTap, kInNodeY);
        node (g, kInNodeX, kInNodeY, 3.4f);
    }

    // inside the stages: In and Link to the sum, through the delay, to the level lights; Feedback back to the sum
    for (int s = 0; s < nmw::kNumStages; ++s)
    {
        const float y = kRowY[s], L = lane (s);
        flow (g, { { x + 62.0f, y + kKnobY - 21.0f }, { x + 62.0f, L }, { x + kMemX, L } }, {}, { { x + 150.0f, L, 'r' } });
        flow (g, { { x + kMemX + kMemW, L }, { x + kLightsX, L } });
        flow (g, { { x + kLightsX + kLightsW, L }, { kOutBus, L } }, { { kRightWay, L } });
        if (shown.stage[s].linked) { flow (g, { { x + kLinkOut, y + kTap }, { x + kLinkOut, L } }); node (g, x + kLinkOut, L); }
        flow (g, { { x + kFbIn, L }, { x + kFbIn, y + kTap } });
        flow (g, { { x + kFbOut, y + kTap }, { x + kFbOut, y + kLoop }, { x + kSum, y + kLoop }, { x + kSum, L } }, {}, { { x + 330.0f, y + kLoop, 'l' } });
        flow (g, { { x + kBackIn, L }, { x + kBackIn, y + kTap } });
        for (float nx : { kFbIn, kBackIn, kSum }) node (g, x + nx, L);
    }
    // between the stages: each into the next (Link), and each back into the one before (Back)
    for (int s = 0; s < 2; ++s)
    {
        const int next = s + 1;
        const float g1 = below (s) + kLinkLane, g2 = below (s) + kBackLane;
        if (shown.stage[next].linked)
        {
            flow (g, { { x + kOutTap, lane (s) }, { x + kOutTap, g1 }, { x + kLinkIn, g1 }, { x + kLinkIn, kRowY[next] + kTap } },
                  { { x + kLinkIn, lane (next) }, { x + kSum, g1 } }, { { x + 345.0f, g1, 'l' } });
            node (g, x + kOutTap, lane (s));
        }
        flow (g, { { x + kBackOut, kRowY[next] + kTap }, { x + kBackOut, g2 }, { x + kSum, g2 }, { x + kSum, kRowY[s] + kLoop } },
              { { x + kBackOut, lane (next) } }, { { x + 300.0f, g2, 'l' } });
    }
    // and round the outside: 3 into 1 on the left, 1 back into 3 on the right
    {
        const float g1 = below (2) + kLinkLane, g2 = below (2) + kBackLane - 1.0f;
        if (ring)
        {
            flow (g, { { x + kOutTap, lane (2) }, { x + kOutTap, g1 }, { kLeftWay, g1 }, { kLeftWay, kTopWay }, { x + kLinkIn, kTopWay }, { x + kLinkIn, kRowY[0] + kTap } },
                  { { x + kLinkIn, lane (0) }, { x + kSum, g1 } }, { { x + 345.0f, g1, 'l' }, { kLeftWay, 325.0f, 'u' } });
            node (g, x + kOutTap, lane (2));
        }
        flow (g, { { x + kBackOut, kRowY[0] + kTap }, { x + kBackOut, kTopWay }, { kRightWay, kTopWay }, { kRightWay, g2 }, { x + kSum, g2 }, { x + kSum, kRowY[2] + kLoop } },
              { { x + kBackOut, lane (0) } }, { { x + 420.0f, g2, 'l' }, { kRightWay, 325.0f, 'd' } });
        for (int s = 0; s < nmw::kNumStages; ++s) node (g, x + kSum, kRowY[s] + kLoop);
    }
    // the three stages to Mix, Mix to Out, Out to the limiter
    flow (g, { { kOutBus, lane (0) }, { kOutBus, kMixY - 6.0f }, { kOutX - 22.0f, kMixY - 6.0f } });
    for (int s = 1; s < nmw::kNumStages; ++s) node (g, kOutBus, lane (s));
    flow (g, { { kOutX + 22.0f, kMixY }, { kOutX + 30.0f, kMixY }, { kOutX + 30.0f, kOutY }, { kOutX + 22.0f, kOutY } });
    flow (g, { { kOutX, kOutY - 22.0f }, { kOutX, 250.0f } });

    // ---- the sections' frames, each with its title set into the top line
    struct Frame { float x, y, w, h; juce::String title; };
    const Frame frames[] = {
        { 14.5f, 66.5f, 98.0f, 489.0f, "INPUT" },
        { kRowX + 0.5f, kRowY[0] + 0.5f, kRowW, kRowH, "STAGE 1" },
        { kRowX + 0.5f, kRowY[1] + 0.5f, kRowW, kRowH, "STAGE 2" },
        { kRowX + 0.5f, kRowY[2] + 0.5f, kRowW, kRowH, "STAGE 3" },
        { 884.5f, 66.5f, 101.0f, 489.0f, "OUTPUT" },
        { 14.5f, kBottomY + 0.5f, 352.0f, kBottomH, "LOOP" },
        { 378.5f, kBottomY + 0.5f, 458.0f, kBottomH, "MOVEMENT" },
        { 848.5f, kBottomY + 0.5f, 137.0f, kBottomH, "PRESETS" } };
    for (const auto& f : frames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, widthOf (f.title, capsFont()) + 12.0f, 10.0f);
        textIn (g, f.title, capsFont(), f.x + 18.0f, f.y + 4.0f, goldText(), juce::Justification::centredLeft);
    }
    for (float y : kRowY)
    {
        box (g, x + kMemX, y + kBoxY, kMemW, kBoxH);
        box (g, x + kLightsX, y + 24.0f, kLightsW, 20.0f);
    }

    // ---- Knob arcs (7:30 round to 4:30) with a dot at each end (and the centre for the two-sided ones), and their labels
    for (const auto& k : knobInfo())
    {
        const float a = isLive (k.id) ? 1.0f : dimAlpha;
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, k.r, k.r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withMultipliedAlpha (a));
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = k.r * 0.70710678f;
        g.fillEllipse (k.x - d - 1.5f, k.y + d - 1.5f, 3.0f, 3.0f);
        g.fillEllipse (k.x + d - 1.5f, k.y + d - 1.5f, 3.0f, 3.0f);
        if (k.bipolar) g.fillEllipse (k.x - 1.5f, k.y - k.r - 1.5f, 3.0f, 3.0f);
        textIn (g, k.label, labelFont(), k.x + 0.5f, k.labelY, text().withMultipliedAlpha (a), juce::Justification::centred);
    }

    // ---- Input, Output
    textIn (g, "FEED", labelFont(), 52.0f, 318.0f, text(), juce::Justification::centred);
    textIn (g, "IN", labelFont(), kInNodeX, 546.0f, text(), juce::Justification::centred);
    textAt (g, "DRY", 220.0f, 577.0f, muted(), 9.0f, juce::Justification::centred, false, 1.2f);
    textAt (g, "LIMITER", kOutX, 94.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    textAt (g, "ALWAYS ON", kOutX, 107.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    box (g, 927.0f, 118.0f, 34.0f, 132.0f);

    // ---- Loop, Movement
    textAt (g, shown.keepGoing ? "ON: THE RING CAN" : "OFF: WITH SILENCE IN,", 33.0f, 646.0f, muted(), 8.5f, juce::Justification::centredLeft, false, 0.3f);
    textAt (g, shown.keepGoing ? "SOUND BY ITSELF" : "THE TAIL DIES AWAY", 33.0f, 659.0f, muted(), 8.5f, juce::Justification::centredLeft, false, 0.3f);
    for (int i = 0; i < 2; ++i)
        textIn (g, "LFO " + juce::String (i + 1), rowFont(), kLfoX[i], kMoveTitleY, goldText(), juce::Justification::centredLeft);
    textIn (g, "FOLLOWER", rowFont(), kFollowX, kMoveTitleY, goldText(), juce::Justification::centredLeft);
    line (g, { { 731.0f, 606.0f }, { 731.0f, 692.0f } }, 0.6f, 0.7f);
}

// ------------------------------------------------------------------------------------------------ live drawing

juce::String NoMoreWaitingPanel::valueText (const KnobInfo& k) const
{
    if (k.stage >= 0)
    {
        const auto& s = shown.stage[k.stage];
        const auto& id = stage[k.stage];
        if (k.id == id[In]) return percentText (s.in);
        if (k.id == id[Link]) return percentText (s.link);
        if (k.id == id[Delay]) return delayText (s.delay, s.sync, proc.getTempo());
        if (k.id == id[Move]) return moveText (s.move);
        if (k.id == id[Feedback]) return percentText (s.feedback);
        if (k.id == id[Back]) return percentText (s.back);
        if (k.id == id[Level]) return levelText (s.level);
        return panText (s.pan);
    }
    if (k.id == breakdown) return percentText (shown.breakdown);
    if (k.id == lag) return msText (nmw::lagMs (shown.lag));
    for (int i = 0; i < 2; ++i)
    {
        if (k.id == lfoRate[i]) return rateText (shown.lfoRate[i], shown.lfoSync[i]);
        if (k.id == lfoSpread[i]) return spreadText (shown.lfoSpread[i]);
    }
    if (k.id == followGain) return followGainText (shown.followGain);
    if (k.id == followSpeed) return msText (nmw::followMs (shown.followSpeed));
    if (k.id == mix) return percentText (shown.mix);
    return levelText (shown.out);
}

void NoMoreWaitingPanel::paintOverChildren (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();

    // (each part is skipped when it is not being redrawn)
    const auto& info = knobInfo();
    for (size_t i = 0; i < info.size() && i < values.size(); ++i)
        if (g.clipRegionIntersects (valueArea (info[i])))
            textAt (g, values[i].text, info[i].x, info[i].labelY + kValueDY, muted().withMultipliedAlpha (values[i].live ? 1.0f : dimAlpha), 9.5f);

    for (int i = 0; i < nmw::kNumStages; ++i)
    {
        const float x = kRowX, y = kRowY[i];
        // What is in the delay: the newest sound on the left, about to come out on the right, in coarse steps
        {
            const float x0 = x + kMemX + 6.0f, w = kMemW - 12.0f, mid = y + 39.0f;
            const int n = nmw::Engine::kMemoryBars;
            juce::RectangleList<float> bars;
            for (int k = 0; k < n; ++k)
            {
                const float h = 2.4f * std::round (10.5f * std::sqrt (std::min (1.0f, eng.memoryBar (i, k))) / 2.4f);
                if (h < 0.3f) continue;
                bars.addWithoutMerging ({ x0 + w * ((float) k + 0.5f) / (float) n - 0.7f, mid - h, 1.4f, 2.0f * h });
            }
            g.setColour (text().withAlpha (0.55f));
            g.fillRectList (bars);
            g.setColour (text().withAlpha (0.35f));
            g.fillRect (x0, mid - 0.25f, w, 0.5f);
        }
        // how long the delay really is right now, and what is going wrong in it
        char buf[32];
        nmw::formatSeconds (eng.delayNow (i), buf, (int) sizeof (buf));
        textAt (g, buf, x + 440.0f, y + 26.5f, text(), 11.0f, juce::Justification::centredRight, true);
        if (const int e = eng.eventNow (i); e > 0) textAt (g, kEventWords[juce::jlimit (0, 4, e)], x + 205.0f, y + 25.5f, muted(), 8.5f, juce::Justification::centredLeft, false, 0.8f);
        // the stage's level, and how much goes through each of its paths
        Lights lights;
        const int on = lit (eng.stagePeak (i), 10);
        for (int k = 0; k < 10; ++k) lights.add (x + 609.0f + 9.1f * (float) k, y + 31.5f, 7.4f, 5.0f, k < on);
        lights.draw (g);
        for (int p = 0; p < nmw::Engine::kNumPaths; ++p)
        {
            const int much = pathLights (eng.pathPeak (i, p));
            for (int k = 0; k < 5; ++k) lights.add (x + kPathLightX[p], y + 110.0f - 7.0f * (float) k, 5.0f, 4.6f, k < much);
            lights.draw (g);
        }
    }

    Lights in, output;
    for (int c = 0; c < 2; ++c)
    {
        const int i = lit (eng.inPeak (c), 10), o = lit (eng.outPeak (c), 15);
        for (int k = 0; k < 10; ++k) in.add (30.0f + 10.0f * (float) c, 508.0f - 8.0f * (float) k, 6.0f, 5.5f, k < i);
        for (int k = 0; k < 15; ++k) output.add (935.0f + 12.0f * (float) c, 239.0f - 8.0f * (float) k, 6.0f, 5.5f, k < o);
    }
    in.draw (g); output.draw (g);

    // Movement: an LFO's lamp lights in its upper half (so it blinks at its rate), the follower's while the input is loud
    for (int k = 0; k < 2; ++k) drawLamp (g, kLfoX[k] + kLfoLamp, kMoveLampY, used[nmw::MoveLfo1 + k] && eng.lfoNow (k) > 0.0f, 2.6f);
    drawLamp (g, kFollowLampX, kMoveLampY, used[nmw::MoveFollow] && eng.followNow() > 0.5f, 2.6f);

    if (g.clipRegionIntersects (presetLineArea()))
        textAt (g, nmw::presets::kInfo[juce::jlimit (0, nmw::presets::kNumPresets - 1, proc.getCurrentProgram())].line, kPresetX, 658.0f, text(), 9.5f);
}

// ================================================================================================ editor

NoMoreWaitingAudioProcessorEditor::NoMoreWaitingAudioProcessorEditor (NoMoreWaitingAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void NoMoreWaitingAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = NoMoreWaitingAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void NoMoreWaitingAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void NoMoreWaitingAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
