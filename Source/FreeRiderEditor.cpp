#include "FreeRiderEditor.h"

using namespace juce;
using core396::coreFont;
using core396::drawSpaced;

static String dbText (float v) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; }
static const core396::Palette& P() { return core396::palette(); }
static float toDb (float lin) { return lin > 1.0e-10f ? 20.f * std::log10 (lin) : -200.f; }
static double nowSec() { return Time::getMillisecondCounterHiRes() * 0.001; }

static void section (Graphics& g, Rectangle<int> r, const String& title)
{
    g.setColour (P().panel); g.fillRoundedRectangle (r.toFloat(), 8.f);
    g.setColour (P().border); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.f, 1.f);
    if (title.isNotEmpty())
        drawSpaced (g, title, { r.getX() + 14, r.getY() + 8, r.getWidth() - 28, 16 }, Justification::centredLeft, 11.f, true, P().label);
}

//==============================================================================
void FreeLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3);
    const float d = jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (d, d);
    const auto c = r.getCentre();
    const float rad = d * 0.5f, ang = a0 + pos * (a1 - a0);
    const float zero = a0 + (float) s.valueToProportionOfLength (jlimit (s.getMinimum(), s.getMaximum(), 0.0)) * (a1 - a0);
    Path bgArc; bgArc.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true);
    g.setColour (P().border); g.strokePath (bgArc, PathStrokeType (3.f, PathStrokeType::curved, PathStrokeType::rounded));
    Path valArc; valArc.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, jmin (zero, ang), jmax (zero, ang), true);
    g.setColour (frui::ride); g.strokePath (valArc, PathStrokeType (3.f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (P().knob); g.fillEllipse (r.reduced (6));
    g.setColour (P().knobEdge); g.drawEllipse (r.reduced (6), 1.f);
    Path ptr; ptr.addRoundedRectangle (-1.25f, -(rad - 8), 2.5f, rad * 0.45f, 1.2f);
    g.setColour (P().cream); g.fillPath (ptr, AffineTransform::rotation (ang).translated (c.x, c.y));
}

void FreeLook::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider&)
{
    const float cx = (float) x + (float) w * 0.5f;
    g.setColour (P().well); g.fillRoundedRectangle (cx - 3, (float) y, 6, (float) h, 3);
    g.setColour (P().border); g.drawRoundedRectangle (cx - 3, (float) y, 6, (float) h, 3, 1);
    auto cap = Rectangle<float> (cx - 16, pos - 8, 32, 16);
    g.setColour (P().knob.brighter (0.25f)); g.fillRoundedRectangle (cap, 3);
    g.setColour (P().knobEdge); g.drawRoundedRectangle (cap, 3, 1);
    g.setColour (P().cream); g.fillRect (cap.getX() + 4, pos - 0.75f, cap.getWidth() - 8, 1.5f);
}

//==============================================================================
VocalMeter::VocalMeter (FreeRiderProcessor& p)
    : FrameDriven (static_cast<juce::Component&> (*this)), proc (p),
      attachment (*p.apvts.getParameter (ID::target), [this] (float v) { targetDb = v; repaint(); }),
      modeSeg (p.param (ID::vlMode), { "PEAK", "RMS", "LUFS" })
{
    modeSeg.fontSize = 9.5f;
    addAndMakeVisible (modeSeg);
    attachment.sendInitialUpdate();
    setTooltip ("The vocal coming in. Drag the Target screen to set the level the rider aims for (Shift = fine, double-click = -21 dBFS)");
}

void VocalMeter::resized() { modeSeg.setBounds (getWidth() - 14 - 150, 6, 150, 18); }
Rectangle<float> VocalMeter::bar() const { return getLocalBounds().toFloat().reduced (16, 0).withTrimmedTop (30).withTrimmedBottom (20); }
float VocalMeter::dbToX (float db) const { auto b = bar(); return b.getX() + (jlimit (kLo, kHi, db) - kLo) / (kHi - kLo) * b.getWidth(); }
float VocalMeter::xToDb (float x) const  { auto b = bar(); return kLo + (x - b.getX()) / b.getWidth() * (kHi - kLo); }

void VocalMeter::onFrame (double dt)
{
    auto& pl = proc.meterPlayer();
    pl.advance();
    const int m = jlimit (0, 2, roundToInt (proc.apvts.getRawParameterValue (ID::vlMode)->load()));
    float v = -200.f;
    const auto& L = pl.last();
    const int nch = jmax (1, L.channels);
    if (m == 0)
    {
        float nPk = -200.f;
        if (pl.gen() != lastGen) for (const auto& f : pl.frames()) nPk = jmax (nPk, toDb (core396::MeterPlayer::maxOf (f.inPeak, nch)));
        v = jmax (nPk, level - (float) (27.0 * dt));
    }
    else if (m == 1) v = pl.isLive() ? toDb (core396::MeterPlayer::maxOf (L.inRms, nch)) : jmax (-200.f, level - (float) (27.0 * dt));
    else v = pl.isLive() ? L.inLufs : jmax (-200.f, level - (float) (27.0 * dt));
    lastGen = pl.gen();
    level = v;
    const double now = nowSec();
    if (level >= hold) { hold = level; holdAt = now; }
    else if (now - holdAt > 1.5) hold = jmax (level, hold - (float) (27.0 * dt));
    repaint();
}

void VocalMeter::paint (Graphics& g)
{
    auto all = getLocalBounds();
    section (g, all, "");
    auto b = bar();
    g.setColour (P().well); g.fillRoundedRectangle (b, 3);
    g.setFont (coreFont (10.f));
    for (int db = (int) kLo; db <= (int) kHi; db += 3)
    {
        const float x = dbToX ((float) db);
        g.setColour (P().border); g.drawVerticalLine ((int) x, b.getY(), b.getBottom());
        if (db % 6 == 0)
        {
            g.setColour (P().dim);
            g.drawText (String (db), Rectangle<float> (x - 15, b.getBottom() + 3, 30, 12), Justification::centred);
        }
    }
    const bool riding = proc.telemetry.riding.load();
    if (level > kLo)
    {
        auto lv = b.reduced (0, 6).withRight (dbToX (level));
        g.setColour (riding ? frui::ride : P().off); g.fillRoundedRectangle (lv, 2);
    }
    if (hold > kLo) { g.setColour (P().cream.withAlpha (0.8f)); g.fillRect (dbToX (hold) - 1.f, b.getY() + 6, 2.f, b.getHeight() - 12); }
    // the rider's own level range while it rides (its detector)
    const float lo = proc.telemetry.rangeLoDb.load(), hi = proc.telemetry.rangeHiDb.load();
    if (hi > kLo && lo > -99.f)
    {
        g.setColour (frui::ride.withAlpha (0.8f));
        g.fillRect (Rectangle<float> (dbToX (lo), b.getY() + 2, jmax (2.f, dbToX (hi) - dbToX (lo)), 3.f));
    }
    // the Target "transparent screen", and the Target after the music lift (dashed)
    auto scr = Rectangle<float> (dbToX (targetDb - kScreenHalf), b.getY() - 4, dbToX (targetDb + kScreenHalf) - dbToX (targetDb - kScreenHalf), b.getHeight() + 8);
    g.setColour (frui::amber.withAlpha (dragging ? 0.30f : 0.18f)); g.fillRoundedRectangle (scr, 3);
    g.setColour (frui::amber); g.drawRoundedRectangle (scr, 3, 1.5f);
    g.fillRect (dbToX (targetDb) - 0.75f, scr.getY(), 1.5f, scr.getHeight());
    const float te = proc.telemetry.targetEff.load();
    if (te - targetDb > 0.1f)
    {
        g.setColour (frui::ride.brighter (0.3f));
        const float x = dbToX (te);
        for (float yy = scr.getY(); yy < scr.getBottom(); yy += 6) g.fillRect (x - 0.75f, yy, 1.5f, 3.f);
    }
    drawSpaced (g, "VOCAL LEVEL", { (int) b.getX(), 7, 140, 16 }, Justification::centredLeft, 11.f, true, P().label);
    g.setColour (frui::amber); g.setFont (coreFont (11.f, true));
    g.drawText ("TARGET " + String (targetDb, 1) + " dBFS", Rectangle<float> (b.getX() + 120, 7, 200, 16), Justification::centredLeft);
    g.setColour (level > -199.f ? P().cream : P().off); g.setFont (core396::monoFont (11.f));
    g.drawText (level > -199.f ? String (level, 1) : String ("-"), modeSeg.getBounds().translated (-70, 0).withWidth (62).toFloat(), Justification::centredRight);
}

void VocalMeter::mouseDown (const MouseEvent& e)
{
    if (e.y < (int) bar().getY() - 6) return;
    dragging = true;
    const float d = xToDb ((float) e.x);
    grabOffset = std::abs (d - targetDb) <= kScreenHalf ? targetDb - d : 0.f;
    downTarget = targetDb;
    attachment.beginGesture();
    attachment.setValueAsPartOfGesture (jlimit (-42.f, 0.f, d + grabOffset));
}
void VocalMeter::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return;
    const float d = e.mods.isShiftDown() ? downTarget + (xToDb ((float) e.x) - xToDb ((float) e.getMouseDownX())) * 0.25f
                                         : xToDb ((float) e.x) + grabOffset;
    attachment.setValueAsPartOfGesture (jlimit (-42.f, 0.f, std::round (d * 10.f) / 10.f));
}
void VocalMeter::mouseUp (const MouseEvent&) { if (dragging) attachment.endGesture(); dragging = false; repaint(); }
void VocalMeter::mouseDoubleClick (const MouseEvent& e) { if (e.y >= (int) bar().getY() - 6) attachment.setValueAsCompleteGesture (-21.f); }

//==============================================================================
RideView::RideView (FreeRiderProcessor& p) : FrameDriven (static_cast<juce::Component&> (*this)), proc (p) {}

void RideView::onFrame (double)
{
    auto& pl = proc.meterPlayer();
    pl.advance();
    if (pl.gen() != lastGen) { lastGen = pl.gen(); repaint(); }
}

void RideView::paint (Graphics& g)
{
    auto all = getLocalBounds();
    section (g, all, "RIDE");
    auto a = all.reduced (14, 0).withTrimmedTop (26).withTrimmedBottom (10).withTrimmedRight (34).toFloat();
    g.setColour (P().well); g.fillRoundedRectangle (a, 3);
    auto& pl = proc.meterPlayer();
    // how many history points make 4 s
    int count = 0; double t = 0;
    while (count < core396::MeterPlayer::kHistory - 1 && t < kSeconds)
    {
        const auto& pt = pl.historyAt (count);
        if (pt.dur <= 0) break;
        t += pt.dur; ++count;
    }
    const float W = a.getWidth(), H = a.getHeight();
    auto xAt = [&] (double secondsBack) { return a.getRight() - (float) (secondsBack / kSeconds) * W; };
    auto levelY = [&] (float lin) { const float db = jlimit (-48.f, 0.f, toDb (lin)); return a.getBottom() - (db + 48.f) / 48.f * H; };
    auto rideY = [&] (float db) { return a.getCentreY() - jlimit (-12.f, 12.f, db) / 12.f * (H * 0.5f - 3.f); };
    // the 0 dB riding line and ±6 dB
    g.setColour (P().border);
    for (float db : { -6.f, 6.f }) g.drawHorizontalLine ((int) rideY (db), a.getX(), a.getRight());
    g.setColour (P().segEdge); g.drawHorizontalLine ((int) rideY (0.f), a.getX(), a.getRight());
    if (count > 1)
    {
        Path in, out, total, duckArea;
        double back = 0;
        std::vector<Point<float>> top, bottom;
        for (int i = 0; i < count; ++i)
        {
            const auto& pt = pl.historyAt (i);
            const float x = xAt (back);
            const float yi = levelY (pt.in), yo = levelY (pt.out);
            if (i == 0) { in.startNewSubPath (x, a.getBottom()); in.lineTo (x, yi); out.startNewSubPath (x, yo); }
            else { in.lineTo (x, yi); out.lineTo (x, yo); }
            const float r = pt.user[0], d = pt.user[1];
            const float yt = rideY (r + d);
            if (i == 0) total.startNewSubPath (x, yt); else total.lineTo (x, yt);
            if (d < -0.05f) { top.push_back ({ x, rideY (r) }); bottom.push_back ({ x, yt }); }
            else if (! top.empty())
            {
                duckArea.startNewSubPath (top.front());
                for (auto& q : top) duckArea.lineTo (q);
                for (auto it = bottom.rbegin(); it != bottom.rend(); ++it) duckArea.lineTo (*it);
                duckArea.closeSubPath(); top.clear(); bottom.clear();
            }
            back += pt.dur;
        }
        if (! top.empty())
        {
            duckArea.startNewSubPath (top.front());
            for (auto& q : top) duckArea.lineTo (q);
            for (auto it = bottom.rbegin(); it != bottom.rend(); ++it) duckArea.lineTo (*it);
            duckArea.closeSubPath();
        }
        in.lineTo (xAt (back), a.getBottom()); in.closeSubPath();
        g.saveState(); g.reduceClipRegion (a.toNearestInt());
        g.setColour (P().inBar.withAlpha (0.35f)); g.fillPath (in);
        g.setColour (frui::ride.withAlpha (0.55f)); g.strokePath (out, PathStrokeType (1.f));
        g.setColour (P().red.withAlpha (0.35f)); g.fillPath (duckArea);
        g.setColour (frui::amber); g.strokePath (total, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        g.restoreState();
    }
    // the riding scale on the right
    g.setFont (coreFont (9.5f));
    for (float db : { 12.f, 6.f, 0.f, -6.f, -12.f })
    {
        g.setColour (db == 0.f ? P().sub : P().dim);
        g.drawText ((db > 0 ? "+" : "") + String ((int) db), Rectangle<float> (a.getRight() + 4, rideY (db) - 6, 30, 12), Justification::centredLeft);
    }
    g.setColour (P().dim);
    g.drawText ("4 s", Rectangle<float> (a.getX() + 4, a.getY() + 2, 30, 12), Justification::centredLeft);
    // the legend
    auto lg = Rectangle<float> ((float) all.getRight() - 300.f, (float) all.getY() + 8.f, 260.f, 14.f);
    auto item = [&] (Colour c, const String& t, float w)
    {
        g.setColour (c); g.fillRect (lg.getX(), lg.getCentreY() - 1.5f, 12.f, 3.f);
        g.setColour (P().sub); g.drawText (t, lg.withTrimmedLeft (16.f).withWidth (w), Justification::centredLeft);
        lg.removeFromLeft (w + 22.f);
    };
    g.setFont (coreFont (10.f));
    item (frui::amber, "riding", 40.f);
    item (P().red.withAlpha (0.7f), "duck", 30.f);
    item (P().inBar, "in", 14.f);
    item (frui::ride, "out", 20.f);
}

//==============================================================================
RiderFader::RiderFader (FreeRiderProcessor& p)
    : proc (p),
      minAtt   (*p.apvts.getParameter (ID::rmin),  [this] (float v) { minDb = v;  repaint(); }),
      maxAtt   (*p.apvts.getParameter (ID::rmax),  [this] (float v) { maxDb = v;  repaint(); }),
      idleAtt  (*p.apvts.getParameter (ID::idle),  [this] (float v) { idleDb = v; repaint(); }),
      riderAtt (*p.apvts.getParameter (ID::rider), [] (float) {})
{
    minAtt.sendInitialUpdate(); maxAtt.sendInitialUpdate(); idleAtt.sendInitialUpdate();
    setTooltip ("Left: drag the Range handles. Right: drag Idle. Middle: hold the fader to ride by hand. Double-click resets.");
}

Rectangle<float> RiderFader::track() const
{
    auto r = getLocalBounds().toFloat();
    return { r.getX() + r.getWidth() * 0.34f, 34.f, r.getWidth() * 0.32f, r.getHeight() - 34.f - 46.f };
}
float RiderFader::dbToY (float db) const { auto t = track(); return t.getBottom() - (jlimit (-12.f, 12.f, db) + 12.f) / 24.f * t.getHeight(); }
float RiderFader::yToDb (float y) const  { auto t = track(); return jlimit (-12.f, 12.f, (t.getBottom() - y) / t.getHeight() * 24.f - 12.f); }

void RiderFader::paint (Graphics& g)
{
    auto all = getLocalBounds();
    section (g, all, "RIDER");
    auto t = track();
    const float lo = jmin (minDb, maxDb - 1.f), hi = jmax (maxDb, lo + 1.f);
    g.setColour (P().well); g.fillRoundedRectangle (t, 4);
    g.setColour (frui::amber.withAlpha (0.10f));
    g.fillRect (Rectangle<float> (t.getX(), dbToY (hi), t.getWidth(), dbToY (lo) - dbToY (hi)));
    g.setFont (coreFont (9.5f));
    for (int db = -12; db <= 12; db += 3)
    {
        const float y = dbToY ((float) db);
        g.setColour (db == 0 ? P().dim : P().border);
        g.drawHorizontalLine ((int) y, t.getX(), t.getX() + (db % 6 == 0 ? 10.f : 6.f));
        g.drawHorizontalLine ((int) y, t.getRight() - (db % 6 == 0 ? 10.f : 6.f), t.getRight());
        if (db % 6 == 0)
        {
            g.setColour (P().dim);
            g.drawText ((db > 0 ? "+" : "") + String (db), Rectangle<float> (t.getX() + 11, y - 6, 24, 12), Justification::centredLeft);
        }
    }
    auto handle = [&] (float db, bool top)
    {
        const float y = dbToY (db), xr = t.getX() - 4, xl = (float) all.getX() + 6;
        Path p; p.addTriangle (xr, y, xr - 11, y - 6, xr - 11, y + 6);
        g.setColour (frui::amber); g.fillPath (p);
        g.setFont (coreFont (9.5f));
        g.drawText (dbText (db).upToFirstOccurrenceOf (" ", false, false), Rectangle<float> (xl, y + (top ? -17.f : 5.f), xr - xl - 2, 12), Justification::centredRight);
    };
    g.setColour (frui::amber.withAlpha (0.35f));
    g.fillRect (t.getX() - 8, dbToY (hi), 2.f, dbToY (lo) - dbToY (hi));
    handle (hi, true); handle (lo, false);
    {
        const float idlePos = lo + (jlimit (-12.f, 12.f, idleDb) + 12.f) / 24.f * (hi - lo);
        const float y = dbToY (idlePos), xl = t.getRight() + 4;
        Path p; p.addTriangle (xl, y, xl + 11, y - 6, xl + 11, y + 6);
        g.setColour (P().label); g.fillPath (p);
        g.setFont (coreFont (9.f));
        g.drawText ("IDLE", Rectangle<float> (xl + 13, y - 6, (float) all.getRight() - xl - 14, 12), Justification::centredLeft);
    }
    const float applied = proc.telemetry.faderDb.load();
    const bool manual = proc.manualActive.load(), riding = proc.telemetry.riding.load();
    const bool ducking = proc.combined() && proc.telemetry.duckGrDb.load() > 0.05f && proc.getMode() != rider::AutoMode::Read;
    auto cap = Rectangle<float> (t.getX() - 2, dbToY (applied) - 10, t.getWidth() + 4, 20);
    g.setColour (P().knob.brighter (manual ? 0.35f : 0.2f)); g.fillRoundedRectangle (cap, 4);
    g.setColour (manual ? frui::amber : (ducking ? P().red : (riding ? frui::ride : P().off))); g.drawRoundedRectangle (cap, 4, 1.5f);
    g.fillRect (cap.getX() + 5, cap.getCentreY() - 0.75f, cap.getWidth() - 10, 1.5f);
    g.setFont (coreFont (15.f, true)); g.setColour (P().cream);
    g.drawText (dbText (applied), Rectangle<float> ((float) all.getX(), t.getBottom() + 8, (float) all.getWidth(), 18), Justification::centred);
    g.setFont (coreFont (9.5f)); g.setColour (P().dim);
    g.drawText (proc.combined() ? "rider + duck" : "range " + String (hi - lo, 0) + " dB",
                Rectangle<float> ((float) all.getX(), t.getBottom() + 26, (float) all.getWidth(), 12), Justification::centred);
}

void RiderFader::mouseDown (const MouseEvent& e)
{
    auto t = track();
    const float x = (float) e.x, y = (float) e.y;
    if (x < t.getX() - 2) grab = std::abs (y - dbToY (maxDb)) < std::abs (y - dbToY (minDb)) ? Grab::max : Grab::min;
    else if (x > t.getRight() + 2) grab = Grab::idle;
    else grab = Grab::cap;
    switch (grab)
    {
        case Grab::min:  minAtt.beginGesture();  break;
        case Grab::max:  maxAtt.beginGesture();  break;
        case Grab::idle: idleAtt.beginGesture(); break;
        case Grab::cap:
            if (proc.getMode() == rider::AutoMode::Read) { riderAtt.beginGesture(); riderAtt.setValueAsPartOfGesture (yToDb (y)); }
            proc.manualDb.store (yToDb (y));
            proc.manualActive.store (true);
            break;
        case Grab::none: break;
    }
}
void RiderFader::mouseDrag (const MouseEvent& e)
{
    const float d = std::round (yToDb ((float) e.y) * 10.f) / 10.f;
    switch (grab)
    {
        case Grab::min:  minAtt.setValueAsPartOfGesture (jlimit (-12.f, jmin (11.f, maxDb - 1.f), d)); break;
        case Grab::max:  maxAtt.setValueAsPartOfGesture (jlimit (jmax (-11.f, minDb + 1.f), 12.f, d)); break;
        case Grab::idle:
        {
            const float lo = jmin (minDb, maxDb - 1.f), hi = jmax (maxDb, lo + 1.f);
            idleAtt.setValueAsPartOfGesture (std::round (((jlimit (lo, hi, d) - lo) / (hi - lo) * 24.f - 12.f) * 10.f) / 10.f);
            break;
        }
        case Grab::cap:
            proc.manualDb.store (d);
            if (proc.getMode() == rider::AutoMode::Read) riderAtt.setValueAsPartOfGesture (d);
            break;
        case Grab::none: break;
    }
    repaint();
}
void RiderFader::mouseUp (const MouseEvent&)
{
    switch (grab)
    {
        case Grab::min:  minAtt.endGesture();  break;
        case Grab::max:  maxAtt.endGesture();  break;
        case Grab::idle: idleAtt.endGesture(); break;
        case Grab::cap:
            if (proc.getMode() == rider::AutoMode::Read) riderAtt.endGesture();
            proc.manualActive.store (false);
            break;
        case Grab::none: break;
    }
    grab = Grab::none;
}
void RiderFader::mouseDoubleClick (const MouseEvent& e)
{
    auto t = track();
    if (e.x < t.getX() - 2) { minAtt.setValueAsCompleteGesture (-6.f); maxAtt.setValueAsCompleteGesture (6.f); }
    else if (e.x > t.getRight() + 2) idleAtt.setValueAsCompleteGesture (0.f);
}

//==============================================================================
OutputSection::OutputSection (FreeRiderProcessor& p)
    : FrameDriven (static_cast<juce::Component&> (*this)), proc (p), modeSeg (p.param (p.ids().meterMode), { "PEAK", "RMS", "LUFS" }), delta (p)
{
    fader.setSliderStyle (Slider::LinearVertical);
    fader.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setTooltip ("OUTPUT: trim after riding and ducking (double-click = 0 dB)");
    faderAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, ID::output, fader);
    modeSeg.fontSize = 9.5f;
    delta.setTooltip ("DELTA: hear only what Free Rider changes");
    for (auto* c : std::initializer_list<Component*> { &fader, &modeSeg, &delta }) addAndMakeVisible (c);
}

int OutputSection::mode() const { const int m = roundToInt (proc.apvts.getRawParameterValue (proc.ids().meterMode)->load()); return m >= 0 && m <= 2 ? m : 0; }

void OutputSection::resized()
{
    modeSeg.setBounds (getWidth() - 14 - 140, 7, 140, 18);
    const int top = 44, h = getHeight() - top - 82, cx = 140;
    scaleArea = { cx - 122, top, 22, h };
    bars[0] = { cx - 94, top, 14, h };          // L OUT
    bars[1] = { cx - 74, top, 14, h };          // L IN
    fader.setBounds (cx - 30, top - 8, 60, h + 16);
    bars[2] = { cx + 60, top, 14, h };          // R IN
    bars[3] = { cx + 80, top, 14, h };          // R OUT
    readArea = { 18, getHeight() - 40, 230, 32 };
    delta.setBounds (getWidth() - 14 - 60, getHeight() - 12 - 60, 60, 60);
}

float OutputSection::toY (float db) const
{
    const auto b = bars[0];
    return (float) b.getBottom() - (jlimit (kLow, kHigh, db) - kLow) / (kHigh - kLow) * (float) b.getHeight();
}

void OutputSection::onFrame (double dt)
{
    auto& pl = proc.meterPlayer();
    pl.advance();
    const double now = nowSec();
    float nPk[2][2] { { -200.f, -200.f }, { -200.f, -200.f } };
    if (pl.gen() != lastGen)
    {
        lastGen = pl.gen();
        for (const auto& f : pl.frames())
            for (int c = 0; c < 2; ++c) { nPk[0][c] = jmax (nPk[0][c], toDb (f.inPeak[c])); nPk[1][c] = jmax (nPk[1][c], toDb (f.outPeak[c])); }
    }
    const auto& L = pl.last();
    const bool live = pl.isLive();
    channels = jmax (1, L.channels);
    const float fall = (float) (27.0 * dt);
    for (int s = 0; s < 2; ++s)
    {
        for (int c = 0; c < 2; ++c)
        {
            pk[s][c] = jmax (nPk[s][c], pk[s][c] - fall);
            if (nPk[s][c] >= hold[s][c]) { hold[s][c] = nPk[s][c]; holdAt[s][c] = now; }
            else if (now - holdAt[s][c] > 1.5) hold[s][c] = jmax (nPk[s][c], hold[s][c] - fall);
            const float r = toDb (s == 0 ? L.inRms[c] : L.outRms[c]);
            rms[s][c] = live ? r : jmax (-200.f, rms[s][c] - fall);
        }
        lufs[s] = live ? (s == 0 ? L.inLufs : L.outLufs) : jmax (-200.f, lufs[s] - fall);
    }
    repaint();
}

void OutputSection::paint (Graphics& g)
{
    section (g, getLocalBounds(), "OUTPUT");
    const int m = mode();
    // the scale (the Core's: -48 ... +6 dB)
    g.setFont (coreFont (9.f));
    for (float db : { 6.f, 0.f, -6.f, -12.f, -18.f, -24.f, -36.f, -48.f })
    {
        const float y = toY (db);
        g.setColour (db == 0.f ? P().sub : P().dim);
        g.drawText ((db > 0 ? "+" : "") + String ((int) db), Rectangle<float> ((float) scaleArea.getX() - 4, y - 6, (float) scaleArea.getWidth(), 12), Justification::centredRight);
        g.setColour (P().border.withAlpha (0.6f));
        g.drawHorizontalLine ((int) y, (float) bars[0].getX() - 3, (float) bars[1].getRight() + 2);
        g.drawHorizontalLine ((int) y, (float) bars[2].getX() - 2, (float) bars[3].getRight() + 3);
    }
    const char* names[4] = { "OUT", "IN", "IN", "OUT" };
    g.setFont (coreFont (9.5f, true)); g.setColour (P().sub);                        // L / R over each pair
    g.drawText ("L", Rectangle<int> (bars[0].getX(), bars[0].getY() - 15, bars[1].getRight() - bars[0].getX(), 12), Justification::centred);
    g.drawText ("R", Rectangle<int> (bars[2].getX(), bars[2].getY() - 15, bars[3].getRight() - bars[2].getX(), 12), Justification::centred);
    for (int i = 0; i < 4; ++i)
    {
        const auto b = bars[i].toFloat();
        const int ch = (i < 2) ? 0 : 1, s = (i == 0 || i == 3) ? 1 : 0;   // [in / out]
        const int c = jmin (ch, channels - 1);
        g.setColour (P().well); g.fillRoundedRectangle (b, 2.f);
        const float v = m == 0 ? pk[s][c] : (m == 1 ? rms[s][c] : lufs[s]);
        if (v > kLow)
        {
            const auto fill = b.withTop (toY (v));
            g.setColour (s == 1 ? frui::ride : P().inBar);
            g.fillRoundedRectangle (fill, 2.f);
            if (v > 0.f) { g.setColour (P().red); g.fillRect (b.withTop (toY (v)).withBottom (toY (0.f))); }
        }
        if (m == 0 && hold[s][c] > kLow) { g.setColour (P().cream); g.fillRect (b.getX(), toY (hold[s][c]) - 1.f, b.getWidth(), 2.f); }
        g.setColour (P().border); g.drawHorizontalLine ((int) toY (0.f), b.getX(), b.getRight());   // 0 dB
        g.setFont (coreFont (8.f, true)); g.setColour (s == 1 ? P().label : P().dim);
        g.drawText (names[i], Rectangle<float> (b.getCentreX() - 10, b.getBottom() + 4, 20, 11), Justification::centred);
    }
    // the readouts: IN, OUT, OUT-IN (MATCH within 0.5 dB), the louder channel, in the meter's mode
    auto val = [&] (int s) { return m == 0 ? jmax (hold[s][0], hold[s][1]) : (m == 1 ? jmax (rms[s][0], rms[s][1]) : lufs[s]); };
    const float vi = val (0), vo = val (1);
    const bool have = vi > -199.f && vo > -199.f;
    const bool match = have && std::abs (vo - vi) <= 0.5f;
    g.setFont (core396::monoFont (10.5f));
    auto txt = [&] (const String& k, const String& v, int x, Colour c)
    {
        g.setColour (P().dim); g.drawText (k, readArea.getX() + x, readArea.getY(), 60, 14, Justification::centredLeft);
        g.setColour (c); g.drawText (v, readArea.getX() + x, readArea.getY() + 15, 60, 16, Justification::centredLeft);
    };
    auto f = [] (float v) { return v > -199.f ? String (v, 1) : String ("-"); };
    txt ("IN", f (vi), 0, P().label);
    txt ("OUT", f (vo), 64, frui::ride);
    txt (core396::u8 ("OUT\xe2\x88\x92IN"), have ? dbText (vo - vi).upToFirstOccurrenceOf (" ", false, false) : String ("-"), 128,
         match ? P().green : P().label);
    g.setColour (match ? P().green : P().well); g.fillEllipse ((float) readArea.getX() + 190, (float) readArea.getY() + 19, 8, 8);
    // the OUTPUT value under the fader
    g.setFont (coreFont (12.f, true)); g.setColour (P().cream);
    g.drawText (dbText (proc.pOutput->load()), fader.getBounds().translated (0, fader.getHeight() + 2).withHeight (16).expanded (20, 0), Justification::centred);
}

//==============================================================================
void Led::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1);
    g.setColour (P().well); g.fillEllipse (r);
    if (b > 0.01f)
    {
        g.setColour (col.withAlpha (0.25f * b)); g.fillEllipse (r);
        g.setColour (col.withAlpha (0.3f + 0.7f * b)); g.fillEllipse (r.reduced (2));
    }
    g.setColour (P().segEdge); g.drawEllipse (r, 1);
}

//==============================================================================
FreeRiderEditor::FreeRiderEditor (FreeRiderProcessor& p)
    : proc (p), titleHotspot (p), presetBar (p), ecoButton (p),
      power (p, core396::PowerLogo::Style::led (frui::ride)),
      meter (p), rideView (p), fader (p), output (p),
      vsens  (p.apvts, ID::vsens,  "VOCAL SENS", 40),
      msens  (p.apvts, ID::msens,  "MUSIC SENS", 40),
      depth  (p.apvts, ID::duckDepth,  "DEPTH", 40),
      thresh (p.apvts, ID::duckThresh, "THRESHOLD", 40),
      attack (p.param (ID::attack), { "SLOW", "FAST" }),
      mode   (p.param (ID::mode),   { "OFF", "WRITE", "READ" }),
      comb   (p.param (ID::comb), "RIDE+DUCK")
{
    setLookAndFeel (&look);
    for (auto* c : std::initializer_list<Component*> { &titleHotspot, &presetBar, &ecoButton, &power, &meter, &rideView, &fader, &output,
                                                       &vsens, &msens, &depth, &thresh, &attack, &mode, &comb, &rideLed, &musicLed })
        addAndMakeVisible (c);
    titleHotspot.linkLogo (power);
    titleHotspot.setTooltip ("Free Rider: credits, information and the block diagram");
    for (auto* l : { &rideLed, &musicLed }) l->setInterceptsMouseClicks (false, false);
    attack.fontSize = 10.f; mode.fontSize = 10.f; comb.fontSize = 10.f;

    auto db = [this] (const String& id) { return [this, id] { return dbText (proc.apvts.getRawParameterValue (id)->load()); }; };
    vsens.valueText = db (ID::vsens);
    msens.valueText = db (ID::msens);
    depth.valueText = [this] { return "-" + String (proc.pDepth->load(), 1) + " dB"; };
    thresh.valueText = [this] { return String (proc.pThresh->load(), 1) + " dBFS"; };
    vsens.setTooltip ("How quiet a sound still counts as vocal: lower = only clear vocal is ridden");
    msens.setTooltip ("How much the music sidechain (track channels 3/4) lifts the Target");
    depth.setTooltip ("The most the ducker takes off");
    thresh.setTooltip ("The key level the ducker starts at");
    attack.setTooltip ("SLOW / FAST: the rider's speed; the ducker follows it");
    mode.setTooltip ("OFF: the rider runs by itself. WRITE: the Rider Fader's moves go onto its lane. READ: the lane plays back.");
    comb.setTooltip ("RIDE+DUCK on: the duck moves the Rider Fader too, and WRITE records rider + duck; in READ the lane plays it "
                     "back and the live duck is off. Off: the lane is the rider's only and the duck stays live in READ.");

    setSize (kWidth, kHeight);
    startTimerHz (30);
}

FreeRiderEditor::~FreeRiderEditor() { stopTimer(); setLookAndFeel (nullptr); }

void FreeRiderEditor::resized()
{
    const int W = getWidth(), m = 16, gap = 8;
    titleHotspot.setBounds (12, 4, 300, 42);
    power.setBounds (W - m - 92, 6, 92, 38);
    ecoButton.setBounds (power.getX() - 10 - core396::EcoButton::kPreferredWidth, 10, core396::EcoButton::kPreferredWidth, core396::EcoButton::kHeight);
    presetBar.setBounds (m, 54, W - 2 * m, core396::PresetBar::kHeight);
    meter.setBounds (m, 92, W - 2 * m, 76);
    rideView.setBounds (m, 176, W - 2 * m, 116);
    const int top = 300, h = 250;
    secVoc   = { m, top, 236, h };
    secRider = { secVoc.getRight() + gap, top, 196, h };
    secOut   = { secRider.getRight() + gap, top, W - m - (secRider.getRight() + gap), h };
    fader.setBounds (secRider);
    output.setBounds (secOut);
    const int bot = top + h + gap, bh = 112;
    secDuck = { m, bot, secRider.getRight() - m, bh };
    secAuto = { secOut.getX(), bot, secOut.getWidth(), bh };
    status  = { m, bot + bh + 4, W - 2 * m, 18 };

    vsens.setBounds (secVoc.getX() + 14, top + 34, 100, 92);
    msens.setBounds (secVoc.getRight() - 14 - 100, top + 34, 100, 92);
    rideLed.setBounds (vsens.getX() + 26, top + 140, 11, 11);
    musicLed.setBounds (msens.getX() + 18, top + 140, 11, 11);
    attack.setBounds (secVoc.getCentreX() - 70, top + 196, 140, 22);

    mode.setBounds (secAuto.getCentreX() - 105, bot + 34, 210, 22);

    comb.setBounds (secDuck.getX() + 14, bot + 56, 112, 22);
    depth.setBounds (secDuck.getX() + 186, bot + 10, 100, 92);
    thresh.setBounds (secDuck.getX() + 300, bot + 10, 100, 92);
    duckBar = { secDuck.getX() + 14, bot + 92, 104, 6 };
}

void FreeRiderEditor::timerCallback()
{
    fader.repaint();
    rideLed.set (proc.telemetry.riding.load() ? 1.f : 0.f, frui::ride);
    musicLed.set (proc.sidechainConnected.load() ? 0.15f + 0.85f * proc.telemetry.musicLed.load() : 0.f, frui::ride);
    repaint (secVoc.getX(), secVoc.getY() + 134, secVoc.getWidth(), 24);
    repaint (secAuto);
    repaint (secDuck);
    repaint (status);
}

void FreeRiderEditor::paint (Graphics& g)
{
    const auto& p = P();
    g.fillAll (p.bg);
    g.setColour (p.bar); g.fillRect (0, 0, getWidth(), 48);
    g.setColour (p.border); g.fillRect (0, 48, getWidth(), 1);
    // the title, as on FreeBass
    g.setColour (p.cream); g.setFont (coreFont (21.f, true));
    g.drawText ("Free Rider", 18, 6, 200, 24, Justification::centredLeft);
    drawSpaced (g, "THE ECOSYSTEM  |  v" + proc.config().about.version, { 18, 29, 260, 14 }, Justification::centredLeft, 9.5f, true, p.dim);

    section (g, secVoc, "VOCAL / MUSIC");
    section (g, secDuck, "DUCK");
    section (g, secAuto, "AUTOMATION");

    // VOCAL / MUSIC: the lamps' captions and ATTACK
    g.setFont (coreFont (10.5f, true));
    const bool riding = proc.telemetry.riding.load();
    g.setColour (riding ? frui::ride : p.off);
    g.drawText (riding ? "RIDE" : "IDLE", rideLed.getRight() + 5, rideLed.getY() - 3, 50, 16, Justification::centredLeft);
    const bool sc = proc.sidechainConnected.load();
    g.setColour (sc ? frui::ride : p.off);
    g.drawText (sc ? "MUSIC " + dbText (proc.telemetry.targetEff.load() - proc.pTarget->load()) : "NO MUSIC",
                musicLed.getRight() + 5, musicLed.getY() - 3, 100, 16, Justification::centredLeft);
    drawSpaced (g, "ATTACK", { attack.getX(), attack.getY() - 18, attack.getWidth(), 14 }, Justification::centred, 10.f, true, p.label);

    // AUTOMATION: what the mode does
    {
        const auto m = proc.getMode();
        g.setFont (coreFont (10.5f)); g.setColour (m == rider::AutoMode::Off ? p.dim : frui::amber);
        g.drawFittedText (m == rider::AutoMode::Write ? (proc.combined() ? "the Rider Fader (rider + duck) goes onto its lane: arm it, host in Write / Touch / Latch"
                                                                         : "the Rider Fader goes onto its lane: arm it, host in Write / Touch / Latch")
                        : m == rider::AutoMode::Read  ? (proc.combined() ? "the lane plays back rider + duck; the live duck is off"
                                                                         : "the lane plays back; the duck stays live")
                                                      : "the rider runs by itself, no automation",
                          Rectangle<int> (secAuto.getX() + 14, secAuto.getY() + 64, secAuto.getWidth() - 28, 40), Justification::centredTop, 3);
    }

    // DUCK: where the key comes from and how much it takes off now
    {
        const int k = proc.ecoKeyKey();
        const bool readOff = proc.combined() && proc.getMode() == rider::AutoMode::Read;
        g.setFont (coreFont (11.f, true));
        g.setColour (k > 0 && ! readOff ? frui::ride : p.off);
        g.drawText (k <= 0 ? String ("OFF: choose ECO > Key") : (readOff ? "FROM " + proc.duckKeyName() + " (in the lane)" : "FROM " + proc.duckKeyName()),
                    secDuck.getX() + 14, secDuck.getY() + 30, 170, 16, Justification::centredLeft);
        auto gr = duckBar.toFloat();
        g.setColour (p.well); g.fillRoundedRectangle (gr, 2);
        const float d = proc.telemetry.duckGrDb.load();
        g.setColour (p.red.withAlpha (0.85f)); g.fillRoundedRectangle (gr.withWidth (jlimit (0.f, 1.f, d / 24.f) * gr.getWidth()), 2);
        g.setFont (core396::monoFont (10.f)); g.setColour (d > 0.05f ? p.label : p.dim);
        g.drawText ("-" + String (d, 1) + " dB", Rectangle<float> (gr.getRight() + 6, gr.getCentreY() - 6, 60, 12), Justification::centredLeft);
    }

    // the status line (warnings first, in red)
    {
        bool warn = false;
        const auto s = proc.statusLine (warn);
        g.setFont (core396::monoFont (10.5f)); g.setColour (warn ? p.red : p.dim);
        g.drawText (s, status, Justification::centredLeft);
    }
}
