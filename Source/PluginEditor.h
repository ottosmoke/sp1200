#pragma once
#include "PluginProcessor.h"
#include <deque>

// =====================================================================================================
//  SP-1200 front panel, drawn in a fixed 1500 x 980 design space and scaled to the window size.
// =====================================================================================================
namespace sped
{
static const juce::Colour kChassis (0xff131416), kPanel (0xff3e4146), kSilver (0xffb9b9b9), kBlue (0xff2f80d0),
                          kCream (0xfff1ecd4), kCreamDk (0xffc9c29d), kLcd (0xffc6e02c), kText (0xffe9e9e9);

inline juce::Font F (float h, bool bold = false, float hs = 0.9f)
{
    juce::Font f (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    f.setHorizontalScale (hs);
    return f;
}
inline juce::String U (const char* utf8) { return juce::String::fromUTF8 (utf8); }

// ---------------------------------------------------------------------------------------------------
class SPLook : public juce::LookAndFeel_V4
{
public:
    SPLook()
    {
        setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xff1c2200));
        setColour (juce::Slider::textBoxBackgroundColourId, kLcd);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff111111));
        setColour (juce::Slider::textBoxHighlightColourId, juce::Colour (0xff6e8a00));
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2c30));
        setColour (juce::TextButton::textColourOffId, kText);
        setColour (juce::Label::textColourId, kText);
        setColour (juce::TextEditor::backgroundColourId, kLcd);
        setColour (juce::TextEditor::textColourId, juce::Colour (0xff1c2200));
        setColour (juce::CaretComponent::caretColourId, juce::Colours::black);
    }

    int getSliderThumbRadius (juce::Slider&) override { return 11; }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float startA, float endA, juce::Slider&) override
    {
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.f);
        const float d = juce::jmin (r.getWidth(), r.getHeight());
        const auto c = r.getCentre();
        const auto kr = juce::Rectangle<float> (d, d).withCentre (c);
        g.setColour (juce::Colour (0xff0b0b0c)); g.fillEllipse (kr.expanded (3.f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35363a), kr.getX(), kr.getY(), juce::Colour (0xff0d0d0f), kr.getRight(), kr.getBottom(), false));
        g.fillEllipse (kr);
        g.setColour (juce::Colour (0xff4a4b50)); g.drawEllipse (kr.reduced (1.f), 1.f);
        const float ang = startA + pos * (endA - startA);
        juce::Path p; p.addRoundedRectangle (-1.8f, -d * 0.5f + 3.f, 3.6f, d * 0.34f, 1.5f);
        g.setColour (juce::Colours::white); g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sp, float mn, float mx, juce::Slider::SliderStyle st, juce::Slider& s) override
    {
        if (st != juce::Slider::LinearVertical) { juce::LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sp, mn, mx, st, s); return; }
        const float cx = (float) x + (float) w * 0.5f;
        g.setColour (juce::Colour (0xff0a0a0b)); g.fillRoundedRectangle (cx - 2.5f, (float) y + 6.f, 5.f, (float) h - 12.f, 2.f);
        juce::Rectangle<float> cap (40.f, 22.f); cap.setCentre (cx, sp);
        g.setColour (juce::Colour (0xff060607)); g.fillRoundedRectangle (cap.translated (0.f, 1.5f), 3.f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3b40), 0.f, cap.getY(), juce::Colour (0xff111214), 0.f, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 3.f);
        g.setColour (juce::Colours::white); g.fillRect (cap.getX() + 3.f, cap.getCentreY() - 1.2f, cap.getWidth() - 6.f, 2.4f);
    }
};

// ---------------------------------------------------------------------------------------------------
class KeyBtn : public juce::Button
{
public:
    enum Style { Cream, Black, Red };
    explicit KeyBtn (Style s = Cream) : juce::Button ({}), style (s) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        const float off = down ? 1.5f : 0.f;
        const juce::Colour top = style == Cream ? kCream : style == Red ? juce::Colour (0xffe0302a) : juce::Colour (0xff1b1c1f);
        const juce::Colour bot = style == Cream ? kCreamDk : style == Red ? juce::Colour (0xff8e1511) : juce::Colour (0xff060607);
        g.setColour (juce::Colour (0xff09090a)); g.fillRoundedRectangle (r.translated (0.f, 2.f).expanded (0.5f), 3.f);
        const auto face = r.translated (0.f, off);
        g.setGradientFill (juce::ColourGradient (top, 0.f, face.getY(), bot, 0.f, face.getBottom(), false));
        g.fillRoundedRectangle (face, 3.f);
        if (style == Black) { g.setColour (juce::Colour (0xff3b3c41)); g.drawRoundedRectangle (face.reduced (4.f), 2.f, 1.3f); }
        if (over && ! down) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRoundedRectangle (face, 3.f); }
        if (getButtonText().isNotEmpty()) { g.setColour (style == Cream ? juce::Colour (0xff1c1c1c) : juce::Colours::white); g.setFont (F (14.f, true, 1.f)); g.drawText (getButtonText(), face, juce::Justification::centred); }
    }
private:
    Style style;
};

class Led : public juce::Component
{
public:
    void set (bool b) { if (b != on) { on = b; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.f);
        if (on) { g.setColour (juce::Colour (0x55ff2a2a)); g.fillEllipse (r.expanded (2.f)); }
        g.setColour (on ? juce::Colour (0xffff3a3a) : juce::Colour (0xff3a1010)); g.fillEllipse (r);
        g.setColour (juce::Colour (0xff0b0b0b)); g.drawEllipse (r, 1.f);
    }
    bool on = false;
};

class Lcd : public juce::Component
{
public:
    void set (const juce::String& a, const juce::String& b) { if (a != l1 || b != l2) { l1 = a; l2 = b; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0b0b0c)); g.fillRoundedRectangle (r, 4.f);
        const auto in = r.reduced (7.f);
        g.setColour (kLcd); g.fillRect (in);
        g.setColour (juce::Colour (0xff222b00));
        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 23.f, juce::Font::bold)));
        auto a = in.reduced (8.f, 3.f);
        g.drawText (l1, a.removeFromTop (a.getHeight() * 0.5f), juce::Justification::centredLeft, false);
        g.drawText (l2, a, juce::Justification::centredLeft, false);
        auto glare = in; g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRect (glare.removeFromTop (in.getHeight() * 0.35f));
    }
    juce::String l1, l2;
};

class PadComp : public juce::Component
{
public:
    std::function<void()> onDown, onUp;
    bool selected = false, active = false, hasChop = true;
    int number = 1;
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.f);
        g.setColour (juce::Colour (0xff070708)); g.fillRoundedRectangle (r.translated (0.f, 2.f), 4.f);
        g.setGradientFill (juce::ColourGradient (active ? juce::Colour (0xff7d9a10) : juce::Colour (0xff1c1d20), 0.f, r.getY(), active ? juce::Colour (0xff3b4a05) : juce::Colour (0xff060607), 0.f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 4.f);
        g.setColour (selected ? kBlue : juce::Colour (0xff35363a)); g.drawRoundedRectangle (r.reduced (4.f), 2.5f, selected ? 2.4f : 1.3f);
        if (active) { g.setColour (kLcd); g.drawRoundedRectangle (r, 4.f, 2.f); }
        g.setColour (juce::Colours::white.withAlpha (hasChop ? 0.8f : 0.3f)); g.setFont (F (13.f, true, 1.f));
        g.drawText (juce::String (number), getLocalBounds().withTrimmedTop (getHeight() - 20), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { if (onDown) onDown(); }
    void mouseUp (const juce::MouseEvent&) override { if (onUp) onUp(); }
};

// ---------------------------------------------------------------------------------------------------
class WaveComp : public juce::Component
{
public:
    explicit WaveComp (SP1200Processor& p) : proc (p) {}
    std::function<void (int)> onSelect;
    int sel = 0, bank = 0;
    std::vector<std::pair<float, float>> peaks;
    int peaksSeen = -1;

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float W = r.getWidth(), H = r.getHeight();
        g.setColour (juce::Colour (0xff0c0d0f)); g.fillRoundedRectangle (r, 4.f);
        g.setColour (juce::Colour (0xff202228)); g.fillRect (0.f, H * 0.5f, W, 1.f);
        const double dur = proc.duration();
        clampView (dur);
        const double v0 = vStart, vLen = vSpan > 0.0 ? vSpan : dur;
        auto X = [&] (double t) { return (float) ((t - v0) / vLen) * W; };
        if (peaks.empty() || dur <= 0.0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.45f)); g.setFont (F (18.f, false, 0.95f));
            g.drawText ("DROP AN AUDIO FILE HERE, OR PRESS LOAD", getLocalBounds(), juce::Justification::centred);
        }
        else
        {
            // regions that are playing right now (behind the waveform)
            for (int v = 0; v < SP1200Processor::kVoices; ++v)
            {
                const int pad = proc.voicePadAt (v);
                if (pad < 0) continue;
                const double s = proc.getChop (pad), pos = proc.voicePosAt (v);
                if (s < 0) continue;
                g.setColour (kLcd.withAlpha (0.28f));
                g.fillRect (X (s), 0.f, juce::jmax (2.f, (float) ((pos - s) / vLen) * W), H);
            }
            g.setColour (juce::Colour (0xff86a8a8));
            if (vLen >= dur * 0.999)
            {
                const float n = (float) peaks.size();
                for (int x = 0; x < (int) W; ++x)
                {
                    const auto& pk = peaks[(size_t) juce::jmin ((int) (x / W * n), (int) peaks.size() - 1)];
                    g.fillRect ((float) x, H * 0.5f - pk.second * H * 0.5f, 1.f, juce::jmax (1.f, (pk.second - pk.first) * H * 0.5f));
                }
            }
            else
            {
                const auto pr = proc.getPeaksRange (v0, v0 + vLen, (int) W);
                for (int x = 0; x < (int) pr.size(); ++x)
                    g.fillRect ((float) x, H * 0.5f - pr[(size_t) x].second * H * 0.5f, 1.f, juce::jmax (1.f, (pr[(size_t) x].second - pr[(size_t) x].first) * H * 0.5f));
            }
            // beat grid from the beat tracker (faint); bars from a downbeat you set with Shift+click (orange)
            {
                const auto bt = proc.getBeats();
                if (bt.size() > 1 && W * (float) ((bt[1] - bt[0]) / vLen) >= 5.f)
                {
                    const double db = proc.getDownbeat(); long jd = -1;
                    if (db >= 0) { double bd = 1e30; for (size_t j = 0; j < bt.size(); ++j) if (std::abs (bt[j] - db) < bd) { bd = std::abs (bt[j] - db); jd = (long) j; } }
                    for (size_t j = 0; j < bt.size(); ++j)
                    {
                        const float x = X (bt[j]); if (x < 0.f || x > W) continue;
                        const bool bar = jd >= 0 && (((long) j - jd) % 4 + 4) % 4 == 0;
                        g.setColour (bar ? juce::Colour (0xffff9a2e).withAlpha (0.75f) : juce::Colours::white.withAlpha (0.13f));
                        g.fillRect (x - 0.5f, bar ? 0.f : H * 0.78f, bar ? 1.5f : 1.f, bar ? H : H * 0.22f);
                    }
                }
            }
            // chop markers
            std::array<bool, SP1200Processor::kPads> act {};
            for (int v = 0; v < SP1200Processor::kVoices; ++v) { const int pad = proc.voicePadAt (v); if (pad >= 0) act[(size_t) pad] = true; }
            for (int i = 0; i < SP1200Processor::kPads; ++i)
            {
                const double c = proc.getChop (i);
                if (c < 0) continue;
                const float x = X (c);
                if (x < -30.f || x > W + 2.f) continue;
                const bool isSel = i == sel, isAct = act[(size_t) i], inBank = i / 16 == bank;
                const juce::Colour col = isAct ? juce::Colours::white : isSel ? kBlue : inBank ? kLcd : juce::Colour (0xff6c6f75);
                g.setColour (col); g.fillRect (x - (isAct ? 1.5f : isSel ? 1.f : 0.5f), 0.f, isAct ? 3.f : isSel ? 2.f : 1.f, H);
                const juce::Rectangle<float> tag (x + 1.f, 2.f + (float) (i % 3) * 14.f, 24.f, 13.f);
                g.setColour (isAct ? kLcd : isSel ? kBlue : juce::Colour (0xff17181b)); g.fillRect (tag);
                g.setColour (isAct ? juce::Colours::black : col); g.setFont (F (11.f, true, 1.f));
                g.drawText (juce::String (i + 1), tag, juce::Justification::centred);
            }
            // play heads
            g.setColour (juce::Colours::white);
            for (int v = 0; v < SP1200Processor::kVoices; ++v)
                if (proc.voicePadAt (v) >= 0) g.fillRect (X (proc.voicePosAt (v)) - 1.f, 0.f, 2.f, H);
        }
        if (! peaks.empty() && dur > 0.0)
        {
            // overview strip (drag to pan) and zoom buttons
            g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (0.f, H - 8.f, W, 8.f);
            if (vLen < dur * 0.999) { g.setColour (kBlue.withAlpha (0.85f)); g.fillRect ((float) (v0 / dur) * W, H - 8.f, juce::jmax (4.f, (float) (vLen / dur) * W), 8.f); }
            const char* bt[3] = { "-", "+", "FIT" };
            for (int i = 0; i < 3; ++i)
            {
                const auto b = btn (i);
                g.setColour (juce::Colour (0xff17181b).withAlpha (0.9f)); g.fillRect (b);
                g.setColour (kText); g.setFont (F (13.f, true, 1.f)); g.drawText (bt[i], b, juce::Justification::centred);
            }
            if (vLen < dur * 0.999) { g.setColour (kText.withAlpha (0.7f)); g.setFont (F (11.f, false, 1.f)); g.drawText (juce::String (dur / vLen, 1) + "x", juce::Rectangle<float> (W - 160.f, 2.f, 60.f, 16.f), juce::Justification::centredRight); }
        }
        if (proc.isBusy())
        {
            g.setColour (juce::Colours::black.withAlpha (0.62f)); g.fillRoundedRectangle (r, 4.f);
            const auto c = r.getCentre().translated (0.f, -10.f);
            const int spokes = 12, phase = (int) ((juce::Time::getMillisecondCounter() / 70) % (juce::uint32) spokes);
            for (int i = 0; i < spokes; ++i)
            {
                const float a = (float) i * juce::MathConstants<float>::twoPi / (float) spokes - juce::MathConstants<float>::halfPi;
                const float alpha = 0.15f + 0.85f * (float) (((phase - i) % spokes + spokes) % spokes) / (float) spokes;
                g.setColour (kLcd.withAlpha (alpha));
                g.drawLine (c.x + std::cos (a) * 15.f, c.y + std::sin (a) * 15.f, c.x + std::cos (a) * 29.f, c.y + std::sin (a) * 29.f, 5.f);
            }
            g.setColour (kLcd); g.setFont (F (17.f, true, 0.95f));
            g.drawText (proc.getBusyText(), juce::Rectangle<float> (0.f, c.y + 36.f, W, 24.f), juce::Justification::centred);
        }
        g.setColour (juce::Colour (0xff17181b)); g.drawRoundedRectangle (r.reduced (0.5f), 4.f, 1.f);
    }

    juce::Rectangle<float> btn (int i) const { return { (float) getWidth() - 92.f + (float) i * 28.f, 2.f, i == 2 ? 36.f : 24.f, 16.f }; }
    double tAt (float x) const { const double dur = proc.duration(); return vStart + (double) x / (double) getWidth() * (vSpan > 0.0 ? vSpan : dur); }
    void clampView (double dur)
    {
        if (dur <= 0.0) { vStart = 0.0; vSpan = 0.0; return; }
        if (vSpan <= 0.0 || vSpan > dur) vSpan = dur;
        vSpan = juce::jmax (vSpan, juce::jmin (dur, 0.02));
        vStart = juce::jlimit (0.0, dur - vSpan, vStart);
    }
    void zoomAt (double factor, double tFocus)
    {
        const double dur = proc.duration(); if (dur <= 0.0) return;
        clampView (dur);
        const double frac = (tFocus - vStart) / vSpan;
        vSpan = juce::jlimit (juce::jmin (dur, 0.02), dur, vSpan / factor);
        vStart = tFocus - frac * vSpan; clampView (dur); repaint();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const double dur = proc.duration(); if (dur <= 0.0) return;
        clampView (dur);
        if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        { vStart += (double) (e.mods.isShiftDown() ? w.deltaY : -w.deltaX) * -vSpan * 0.5; clampView (dur); repaint(); }
        else zoomAt (std::pow (2.0, (double) w.deltaY * 3.0), tAt (e.position.x));
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const double dur = proc.duration();
        if (dur <= 0.0) return;
        clampView (dur); mode = 0;
        if (e.position.y < 20.f)
        {
            for (int i = 0; i < 3; ++i) if (btn (i).contains (e.position))
            {
                if (i == 0) zoomAt (0.5, vStart + vSpan * 0.5); else if (i == 1) zoomAt (2.0, vStart + vSpan * 0.5); else { vStart = 0.0; vSpan = dur; repaint(); }
                return;
            }
        }
        if (e.position.y >= (float) getHeight() - 10.f || e.mods.isRightButtonDown() || e.mods.isMiddleButtonDown() || e.mods.isAltDown())
        {
            mode = (e.position.y >= (float) getHeight() - 10.f) ? 2 : 1; panStart = vStart;
            if (mode == 2) { vStart = (double) e.position.x / (double) getWidth() * dur - vSpan * 0.5; clampView (dur); repaint(); panStart = vStart; }
            return;
        }
        if (e.mods.isShiftDown())
        {
            const auto bt = proc.getBeats(); double t0 = tAt (e.position.x);
            if (! bt.empty()) { double bd = 1e30; for (double b : bt) if (std::abs (b - tAt (e.position.x)) < bd) { bd = std::abs (b - tAt (e.position.x)); t0 = b; } }
            proc.setDownbeat (t0); repaint(); return;
        }
        const double t = tAt (e.position.x), tol = 7.0 / (double) getWidth() * vSpan;
        int best = -1; double bd = tol;
        for (int i = 0; i < SP1200Processor::kPads; ++i)
        { const double c = proc.getChop (i); if (c >= 0 && std::abs (c - t) < bd) { bd = std::abs (c - t); best = i; } }
        if (best >= 0) { if (onSelect) onSelect (best); sel = best; }
        else proc.setChop (sel, juce::jlimit (0.0, dur, t));
        mode = 3; repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const double dur = proc.duration(); if (dur <= 0.0) return;
        if (mode == 1) { vStart = panStart - (double) e.getDistanceFromDragStartX() / (double) getWidth() * vSpan; clampView (dur); repaint(); }
        else if (mode == 2) { vStart = panStart + (double) e.getDistanceFromDragStartX() / (double) getWidth() * dur; clampView (dur); repaint(); }
        else if (mode == 3) { proc.setChop (sel, juce::jlimit (0.0, dur, tAt (e.position.x))); repaint(); }
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        const bool was = mode == 3; mode = 0;
        if (! was) return;
        const int pad = sel; proc.padDown (pad);
        juce::WeakReference<SP1200Processor> w (&proc);
        juce::Timer::callAfterDelay (500, [w, pad] { if (w != nullptr) w->padUp (pad); });
    }
private:
    SP1200Processor& proc;
    int mode = 0; double vStart = 0.0, vSpan = 0.0, panStart = 0.0;
};

struct Panel : public juce::Component
{
    void paint (juce::Graphics& g) override
    {
        g.fillAll (kChassis);
        g.setColour (kPanel); g.fillRoundedRectangle (30.f, 30.f, 1440.f, 920.f, 6.f);
        g.setColour (kSilver); g.fillRect (30.f, 30.f, 1440.f, 88.f);
        g.setColour (juce::Colour (0xff111111)); g.setFont (F (58.f, true, 0.78f));
        g.drawText ("SP 1200", 60, 34, 280, 80, juce::Justification::centredLeft);
        g.setFont (F (11.f, false, 1.f));
        g.drawText ("S A M P L I N G    P E R C U S S I O N", 340, 62, 400, 20, juce::Justification::centredLeft);
        g.setColour (kSilver); g.fillRect (30.f, 880.f, 1440.f, 70.f);
        g.setColour (juce::Colour (0xff111111)); g.setFont (F (34.f, false, 0.82f));
        g.drawText ("E-mu Systems, Inc.", 60, 884, 500, 62, juce::Justification::centredLeft);

        auto heading = [&] (const juce::String& t, int x, int y, int w)
        {
            g.setColour (kText); g.setFont (F (24.f, false, 0.84f)); g.drawText (t, x, y, w, 26, juce::Justification::centredLeft);
            g.setColour (kBlue); g.fillRect (x, y + 28, w, 3);
        };
        heading ("Set-up", 60, 132, 320);  heading ("Disk", 410, 132, 210);  heading ("Sync", 650, 132, 200);
        heading ("Sample", 880, 132, 210); heading ("Master Control", 1130, 132, 310);
        heading ("Programming", 60, 356, 1030); heading ("Performance", 60, 600, 1030);

        g.setColour (juce::Colour (0xff6e7177));
        for (int k = 0; k < 9; ++k) g.fillRect (150.f, 650.f + (float) k * 13.f, 920.f, 1.f);
        g.setColour (kBlue); g.fillRect (1130, 712, 310, 3);

        // Crunch knob scale: five notches, the SP-1200 notch is the default
        {
            const float cx = 1034.f, cy = 292.f, a0 = juce::MathConstants<float>::pi * 1.2f, sweep = juce::MathConstants<float>::pi * 1.6f;
            const char* nm[5] = { "CLEAN", "SP-1200", "HOT", "DIRTY", "CRUSH" };
            for (int i = 0; i < 5; ++i)
            {
                const float a = a0 + sweep * (float) i / 4.f, sx = std::sin (a), sy = -std::cos (a);
                const bool def = i == 1;
                g.setColour (def ? kLcd : kText); g.drawLine (cx + sx * 36.f, cy + sy * 36.f, cx + sx * (def ? 46.f : 43.f), cy + sy * (def ? 46.f : 43.f), def ? 3.f : 2.f);
                g.setFont (F (def ? 11.5f : 10.5f, def, 1.f));
                const float ex = cx + sx * 46.f, ey = cy + sy * 46.f;
                juce::Rectangle<float> box (50.f, 14.f);
                if (i == 0) box.setPosition (cx - 62.f, cy + 34.f);
                else if (i == 4) box.setPosition (cx + 12.f, cy + 34.f);
                else if (i == 1) box.setPosition (ex - 54.f, ey - 8.f);
                else if (i == 3) box.setPosition (ex + 4.f, ey - 8.f);
                else box.setPosition (ex - 25.f, ey - 16.f);
                g.drawText (nm[i], box, (i == 0 || i == 1) ? juce::Justification::centredRight : (i == 3 || i == 4) ? juce::Justification::centredLeft : juce::Justification::centred);
            }
            for (int i = 0; i < 4; ++i)       // small ticks between the notches
            {
                const float a = a0 + sweep * ((float) i + 0.5f) / 4.f;
                g.setColour (kText.withAlpha (0.4f)); g.drawLine (cx + std::sin (a) * 36.f, cy - std::cos (a) * 36.f, cx + std::sin (a) * 40.f, cy - std::cos (a) * 40.f, 1.f);
            }
            g.setColour (kText); g.setFont (F (12.f, false, 1.f));
            g.drawText ("Crunch", juce::Rectangle<float> (cx - 24.f, cy + 48.f, 48.f, 14.f), juce::Justification::centred);
        }
    }
};
} // namespace sped

// =====================================================================================================
class SP1200Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
    using APVTS = juce::AudioProcessorValueTreeState;
    static constexpr int DW = 1500, DH = 980;

    struct Row { sped::Led* led = nullptr; sped::KeyBtn* key = nullptr; juce::Label* label = nullptr; };

public:
    explicit SP1200Editor (SP1200Processor& p)
        : AudioProcessorEditor (p), proc (p), wave (p)
    {
        using namespace sped;
        setLookAndFeel (&look);
        panel.setBounds (0, 0, DW, DH);
        addAndMakeVisible (panel);

        // ---------------------------------------------------------------- small builders
        auto label = [this] (const juce::String& t, int x, int y, int w, int h, float fs = 12.f, juce::Justification j = juce::Justification::centredLeft, bool bold = false) -> juce::Label*
        {
            auto* l = labels.emplace_back (std::make_unique<juce::Label>()).get();
            l->setText (t, juce::dontSendNotification); l->setFont (sped::F (fs, bold)); l->setJustificationType (j);
            l->setColour (juce::Label::textColourId, sped::kText); l->setInterceptsMouseClicks (false, false);
            l->setBounds (x, y, w, h); panel.addAndMakeVisible (*l); return l;
        };
        auto key = [this] (KeyBtn::Style st, int x, int y, int w, int h) -> KeyBtn*
        {
            auto* k = keys.emplace_back (std::make_unique<KeyBtn> (st)).get();
            k->setBounds (x, y, w, h); panel.addAndMakeVisible (*k); return k;
        };
        auto led = [this] (int x, int y) -> Led*
        {
            auto* l = leds.emplace_back (std::make_unique<Led>()).get();
            l->setBounds (x, y, 11, 11); panel.addAndMakeVisible (*l); return l;
        };
        auto row = [&] (int x, int y, const juce::String& text, int lw = 250) -> Row
        {
            Row r; r.led = led (x, y + 3); r.key = key (KeyBtn::Cream, x + 20, y, 24, 17); r.label = label (text, x + 52, y - 2, lw, 21, 13.f); return r;
        };
        auto bar = [this] (juce::Slider& s, int x, int y, int w) { s.setSliderStyle (juce::Slider::IncDecButtons); s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 56, 22);
                                                                   s.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_AutoDirection); s.setBounds (x, y, w, 22); panel.addAndMakeVisible (s); };
        auto knob = [this] (juce::Slider& s, int cx, int cy) { s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                                                               s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
                                                               s.setBounds (cx - 36, cy - 36, 72, 72); panel.addAndMakeVisible (s); };

        // ---------------------------------------------------------------- Set-up
        monoRow = row (60, 172, "Mono voices  (off = poly, 8 voices)");
        playRow = row (60, 196, "Play mode");
        bitRow  = row (60, 220, "12-bit / 26.04 kHz converter");
        keepRow = row (60, 244, "Keep pitch when stretching");
        memRow  = row (60, 268, "Bypass 10 s memory limit");
        for (auto* r : { &monoRow, &bitRow, &keepRow, &memRow }) r->key->setClickingTogglesState (true);
        playRow.key->onClick = [this] { cycleChoice ("playmode", 3); };
        label ("Base MIDI note", 112, 290, 130, 21, 13.f);
        bar (baseS, 250, 292, 120);

        // ---------------------------------------------------------------- Disk
        loadRow = row (410, 172, "Load sample...", 150);
        sepRow  = row (410, 196, "Separate stems", 150);
        loadRow.key->onClick = [this] { openChooser(); };
        sepRow.key->onClick = [this] { proc.separateStems(); };
        static const char* stemNames[] = { "Full mix", "Drums", "Bass", "Vocals", "Keys" };
        for (int k = 0; k < 5; ++k)
        {
            stemRow[k] = row (410, 220 + k * 24, stemNames[k], 150);
            stemRow[k].key->onClick = [this, k] { setChoice ("stem", k); };
        }

        // ---------------------------------------------------------------- Sync
        hostLabel = label ("BPM (manual)", 650, 170, 90, 21, 13.f);  bar (hostS, 742, 170, 108);
        label ("Sample BPM", 650, 198, 90, 21, 13.f);     bar (sbpmS, 742, 198, 108);
        {
            const juce::String t[3] = { U ("\xc3\xb7 2"), U ("\xc3\x97 2"), "DETECT" };
            const int xs[3] = { 650, 716, 782 }, ws[3] = { 60, 60, 68 };
            for (int i = 0; i < 3; ++i) { auto* k = key (KeyBtn::Cream, xs[i], 224, ws[i], 26); k->setButtonText (t[i]);
                                          k->onClick = [this, i] { if (i == 0) scaleBpm (0.5f); else if (i == 1) scaleBpm (2.f); else proc.detectBpm(); }; }
        }
        label ("Key", 650, 262, 40, 21, 13.f);
        keyDisp = label ("--", 690, 261, 80, 22, 15.f, juce::Justification::centred, true);
        keyDisp->setColour (juce::Label::backgroundColourId, kLcd); keyDisp->setColour (juce::Label::textColourId, juce::Colour (0xff1c2200));
        keyDn = key (KeyBtn::Cream, 776, 262, 26, 19);  keyUp = key (KeyBtn::Cream, 806, 262, 26, 19);
        label ("-", 776, 282, 26, 14, 11.f, juce::Justification::centred); label ("+", 806, 282, 26, 14, 11.f, juce::Justification::centred);
        keyDn->onClick = [this] { stepKey (-1); }; keyUp->onClick = [this] { stepKey (1); };
        label ("Key reset", 650, 300, 100, 21, 12.f); keyRs = key (KeyBtn::Cream, 742, 302, 26, 17); keyRs->onClick = [this] { setKeyShift (0); };
        octRow = row (650, 322, "Auto octave match", 150);
        octRow.key->setClickingTogglesState (true);
        smoothRow = row (830, 322, "Smooth playback", 150);
        smoothRow.key->setClickingTogglesState (true);
        speedLabel = label ("Speed 100%", 650, 342, 200, 18, 12.f);

        // ---------------------------------------------------------------- Sample (red key = find samples)
        findKey = key (KeyBtn::Red, 888, 176, 32, 32);
        findKey->onClick = [this] { proc.findSamples(); };
        label ("1  Find samples", 930, 175, 160, 18, 12.f); label ("2  Beat chop", 930, 193, 160, 18, 12.f); label ("3  Random", 930, 211, 160, 18, 12.f);
        knob (gainS, 905, 292);  knob (crunchS, 1034, 292);  crunchS.setBounds (1034 - 31, 292 - 31, 62, 62);
        label ("Gain", 875, 330, 60, 18, 12.f, juce::Justification::centred);

        // ---------------------------------------------------------------- Programming
        static const char* topL[9] = { "Beat", "Random", "Clear", "Beat grid", "Chops", "Detect", "Sample BPM", "Sample BPM", "Reset" };
        static const char* botL[9] = { "Chop", "Chops", "All chops", "", "", "BPM", "", "", "Pads" };
        for (int i = 0; i < 9; ++i)
        {
            const int x = 82 + i * 113;
            label (topL[i], x - 38, 388, 110, 16, 12.f, juce::Justification::centred);
            progLabel[i] = label (botL[i], x - 38, 438, 110, 16, 12.f, juce::Justification::centred);
            progKey[i] = key (KeyBtn::Cream, x, 406, 34, 30);
        }
        progLabel[6]->setText (U ("\xc3\xb7 2"), juce::dontSendNotification);
        progLabel[7]->setText (U ("\xc3\x97 2"), juce::dontSendNotification);
        progKey[0]->onClick = [this] { proc.beatChop(); };
        progKey[1]->onClick = [this] { proc.randomChops(); };
        progKey[2]->onClick = [this] { proc.clearChops(); };
        progKey[3]->onClick = [this] { cycleChoice ("griddiv", 7); };
        progKey[4]->onClick = [this] { cycleChoice ("nchops", 4); };
        progKey[5]->onClick = [this] { proc.detectBpm(); };
        progKey[6]->onClick = [this] { scaleBpm (0.5f); };
        progKey[7]->onClick = [this] { scaleBpm (2.f); };
        progKey[8]->onClick = [this] { resetPads(); };

        // ---------------------------------------------------------------- waveform
        wave.setBounds (60, 462, 1030, 128);
        panel.addAndMakeVisible (wave);
        wave.onSelect = [this] (int pad) { proc.selPad.store (pad); };

        // ---------------------------------------------------------------- Performance
        modeKey = key (KeyBtn::Cream, 62, 650, 28, 28);
        modeKey->onClick = [this] { mode = (mode + 1) % 3; refreshFaders(); };
        static const char* modeNames[] = { "Tune", "Decay", "Mix" };
        for (int m = 0; m < 3; ++m) { modeLed[m] = led (96, 648 + m * 24); label (modeNames[m], 112, 644 + m * 24, 70, 20, 13.f); }
        bankKey = key (KeyBtn::Cream, 62, 786, 28, 28);
        bankKey->onClick = [this] { bank = 1 - bank; refreshFaders(); };
        for (int b = 0; b < 2; ++b) { bankLed[b] = led (96, 784 + b * 24); label (b == 0 ? "Bank A" : "Bank B", 112, 780 + b * 24, 50, 20, 13.f); }

        for (int i = 0; i < 16; ++i)
        {
            const int cx = 190 + (int) std::lround (i * 56.5);
            auto& f = fader[i];
            f.setSliderStyle (juce::Slider::LinearVertical); f.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            f.setBounds (cx - 20, 636, 40, 130); panel.addAndMakeVisible (f);
            f.onValueChange = [this, i] { proc.setPadValue (mode, bank * 16 + i, (float) fader[i].getValue()); };
            auto& pd = pads[i];
            pd.setBounds (cx - 23, 778, 46, 46); panel.addAndMakeVisible (pd);
            pd.onDown = [this, i] { const int pad = bank * 16 + i; proc.selPad.store (pad); proc.padDown (pad); };
            pd.onUp = [this, i] { proc.padUp (bank * 16 + i); };
        }

        // ---------------------------------------------------------------- Master control
        panel.addAndMakeVisible (lcd); lcd.setBounds (1130, 176, 310, 84);
        const int sx[4] = { 1150, 1226, 1302, 1378 };
        const char* sl[4] = { "Key -", "Pad <", "Pad >", "Key +" };
        for (int i = 0; i < 4; ++i) { smallKey[i] = key (KeyBtn::Cream, sx[i] - 18, 282, 36, 30); label (sl[i], sx[i] - 40, 316, 80, 16, 12.f, juce::Justification::centred); }
        smallKey[0]->onClick = [this] { stepKey (-1); };
        smallKey[1]->onClick = [this] { proc.selPad.store ((sel + 31) % 32); };
        smallKey[2]->onClick = [this] { proc.selPad.store ((sel + 1) % 32); };
        smallKey[3]->onClick = [this] { stepKey (1); };
        {
            juce::Slider* ks[4] = { &levelS, &noiseS, &attackS, &releaseS };
            const char* nm[4] = { "Mix Volume", "Noise Floor", "Attack", "Release" };
            for (int i = 0; i < 4; ++i)
            {
                const int cx = 1168 + i * 78;
                knob (*ks[i], cx, 385); ks[i]->setBounds (cx - 31, 385 - 31, 62, 62);
                label (nm[i], cx - 40, 420, 80, 16, 12.f, juce::Justification::centred);
            }
        }

        for (int n = 1; n <= 10; ++n)
        {
            const int col = n == 10 ? 1 : (n - 1) % 3, rw = n == 10 ? 3 : (n - 1) / 3;
            const int cx = 1205 + col * 80, cy = 500 + rw * 55;
            label (juce::String (n % 10), cx - 20, cy - 34, 40, 14, 12.f, juce::Justification::centred);
            auto* k = key (KeyBtn::Cream, cx - 18, cy - 17, 36, 30);
            k->onClick = [this, n] { proc.selPad.store (bank * 16 + n - 1); };
        }

        clearKey = key (KeyBtn::Black, 1147, 730, 46, 46);  stopKey = key (KeyBtn::Black, 1262, 730, 46, 46);  audKey = key (KeyBtn::Red, 1377, 730, 46, 46);
        label ("Clear Pad", 1130, 782, 80, 16, 12.f, juce::Justification::centred); label ("Stop", 1245, 782, 80, 16, 12.f, juce::Justification::centred);
        label ("Audition", 1360, 782, 80, 16, 12.f, juce::Justification::centred);
        clearKey->onClick = [this] { proc.clearPad (sel); };
        stopKey->onClick = [this] { proc.panic(); };
        audKey->onStateChange = [this]
        {
            const bool d = audKey->isDown();
            if (d && ! audHeld) { audHeld = true; proc.padDown (sel); } else if (! d && audHeld) { audHeld = false; proc.padUp (sel); }
        };

        // ---------------------------------------------------------------- parameter attachments
        monoA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "mono", *monoRow.key);
        bitA  = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "crunch", *bitRow.key);
        octA  = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "autooct", *octRow.key);
        smoothA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "smooth", *smoothRow.key);
        keepA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "keepstretch", *keepRow.key);
        memA  = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "nomem", *memRow.key);
        baseA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "basenote", baseS);
        hostA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "hostbpm", hostS);
        sbpmA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "sbpm", sbpmS);
        gainA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "gain", gainS);
        crunchA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "crunchamt", crunchS);
        crunchS.setDoubleClickReturnValue (true, 0.25);
        levelA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "level", levelS);
        noiseA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "noise", noiseS);
        attackA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "attack", attackS);
        releaseA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "release", releaseS);
        attackS.textFromValueFunction = [] (double x) { return juce::String (400.0 * x * x, 0) + " ms attack"; };
        releaseS.textFromValueFunction = [] (double x) { return juce::String (8.0 + 1500.0 * x * x, 0) + " ms release"; };
        for (auto* s : { &attackS, &releaseS }) { s->setPopupDisplayEnabled (true, true, this); s->setDoubleClickReturnValue (true, 0.0); }

        setWantsKeyboardFocus (true);
        refreshFaders();
        setResizable (true, true);
        setResizeLimits (750, 490, 2250, 1470);
        getConstrainer()->setFixedAspectRatio ((double) DW / DH);
        setSize (1200, 784);
        startTimerHz (30);
    }

    ~SP1200Editor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override { g.fillAll (sped::kChassis); }
    void resized() override { panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) DW)); }

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override
    {
        juce::Array<juce::File> files; for (auto& s : f) files.add (juce::File (s));
        proc.loadFiles (files);
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::upKey) { stepKey (1); return true; }
        if (k == juce::KeyPress::downKey) { stepKey (-1); return true; }
        return false;
    }

private:
    // ------------------------------------------------------------------ helpers
    int getChoice (const char* id) const { return (int) std::lround (proc.apvts.getRawParameterValue (id)->load()); }
    void setChoice (const char* id, int v)
    { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); }
    void cycleChoice (const char* id, int count) { setChoice (id, (getChoice (id) + 1) % count); }
    void setKeyShift (int v) { setChoice ("keyshift", juce::jlimit (-12, 12, v)); }
    void stepKey (int d) { setKeyShift (getChoice ("keyshift") + d); }
    void scaleBpm (float k) { proc.setSampleBpm (proc.sampleBpm() * (double) k); }
    void resetPads()
    {
        for (int i = 0; i < SP1200Processor::kPads; ++i) { proc.setPadValue (0, i, 0.f); proc.setPadValue (1, i, 1.f); proc.setPadValue (2, i, 0.8f); }
        refreshFaders();
    }
    void openChooser()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a sample (or several stems)", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc) { const auto r = fc.getResults(); if (r.size() > 0) proc.loadFiles (r); });
    }
    void refreshFaders()
    {
        for (int i = 0; i < 16; ++i)
        {
            auto& f = fader[i];
            if (mode == 0) { f.setRange (-12.0, 12.0, 0.01); f.setDoubleClickReturnValue (true, 0.0); }
            else if (mode == 1) { f.setRange (0.0, 1.0, 0.005); f.setDoubleClickReturnValue (true, 1.0); }
            else { f.setRange (0.0, 1.0, 0.005); f.setDoubleClickReturnValue (true, 0.8); }
            f.setValue (proc.getPadValue (mode, bank * 16 + i), juce::dontSendNotification);
        }
    }

    // ------------------------------------------------------------------ 30 Hz refresh
    void timerCallback() override
    {
        const int selNow = proc.selPad.load();
        if (selNow != lastSel) { lastSel = selNow; sel = selNow; bank = selNow / 16; refreshFaders(); }

        std::uint32_t mask = 0;
        for (int v = 0; v < SP1200Processor::kVoices; ++v) { const int p = proc.voicePadAt (v); if (p >= 0) mask |= (1u << p); }
        for (int i = 0; i < 16; ++i)
        {
            const int pad = bank * 16 + i; auto& pd = pads[i];
            const bool s = pad == sel, a = (mask >> pad) & 1u, h = proc.getChop (pad) >= 0.0;
            if (s != pd.selected || a != pd.active || h != pd.hasChop || pd.number != pad + 1) { pd.selected = s; pd.active = a; pd.hasChop = h; pd.number = pad + 1; pd.repaint(); }
        }

        double chopSum = 0; for (int i = 0; i < SP1200Processor::kPads; ++i) chopSum += proc.getChop (i) * (i + 1);
        const bool busyNow = proc.isBusy(); const bool needWave = mask != 0 || busyNow || busyNow != lastBusy || chopSum != lastChopSum || wave.sel != sel || wave.bank != bank || proc.peaksVersion() != wave.peaksSeen;
        if (proc.peaksVersion() != wave.peaksSeen) { wave.peaks = proc.getPeaks(); wave.peaksSeen = proc.peaksVersion(); }
        lastBusy = busyNow; lastChopSum = chopSum; wave.sel = sel; wave.bank = bank;
        if (needWave) wave.repaint();

        // LCD
        const double hb = proc.hostBpmA.load();
        juce::String l2;
        if (proc.isBusy()) l2 = proc.getBusyText().substring (0, 21) + juce::String::repeatedString (".", (int) ((juce::Time::getMillisecondCounter() / 300) % 4));
        else { l2 = proc.getStatusText(); if (l2.isEmpty()) l2 = "LOAD A SAMPLE"; l2 = l2.substring (0, 23); }
        const int ln = proc.lastNote.load();
        lcd.set (ln >= 0 ? juce::String::formatted ("PAD %02d N%d BPM %5.1f", sel + 1, ln, hb) : juce::String::formatted ("PAD %02d  BPM %5.1f", sel + 1, hb), l2);

        // LEDs and dynamic labels
        monoRow.led->set (monoRow.key->getToggleState());   bitRow.led->set (bitRow.key->getToggleState());
        keepRow.led->set (keepRow.key->getToggleState());   memRow.led->set (memRow.key->getToggleState());
        static const char* pm[] = { "Play mode:  TRIGGER (holds)", "Play mode:  GATE (slice)", "Play mode:  ONE-SHOT (slice)" };
        playRow.led->set (true); setText (playRow.label, pm[juce::jlimit (0, 2, getChoice ("playmode"))]);
        const int stem = getChoice ("stem");
        for (int k = 0; k < 5; ++k) { stemRow[k].led->set (k == stem); stemRow[k].label->setAlpha (proc.hasStem (k) ? 1.f : 0.4f); }
        for (int m = 0; m < 3; ++m) modeLed[m]->set (m == mode);
        for (int b = 0; b < 2; ++b) bankLed[b]->set (b == bank);
        static const char* gd[] = { "Auto", "1/4 beat", "1/2 beat", "1 beat", "2 beats", "1 bar", "2 bars" };
        setText (progLabel[3], gd[juce::jlimit (0, 6, getChoice ("griddiv"))]);
        setText (progLabel[4], juce::String (proc.nChops()));
        setText (hostLabel, proc.hostHasBpm.load() ? "BPM (FL tempo)" : "BPM (manual)"); hostS.setEnabled (! proc.hostHasBpm.load());
        setText (keyDisp, proc.keyName());
        setText (speedLabel, juce::String::formatted ("Sample %.1f BPM  >  stretch %.1f %%", proc.stretchBpm(), hb / juce::jmax (1.0, proc.stretchBpm()) * 100.0));
        octRow.led->set (octRow.key->getToggleState());   smoothRow.led->set (smoothRow.key->getToggleState());
    }
    static void setText (juce::Label* l, const juce::String& t) { if (l->getText() != t) l->setText (t, juce::dontSendNotification); }

    // ------------------------------------------------------------------ members (declaration order matters for destruction)
    sped::SPLook look;
    SP1200Processor& proc;
    sped::Panel panel;
    sped::WaveComp wave;
    sped::Lcd lcd;
    std::deque<std::unique_ptr<juce::Label>> labels;
    std::deque<std::unique_ptr<sped::KeyBtn>> keys;
    std::deque<std::unique_ptr<sped::Led>> leds;

    Row octRow, smoothRow, monoRow, playRow, bitRow, keepRow, memRow, loadRow, sepRow, stemRow[5];
    juce::Slider baseS, hostS, sbpmS, gainS, crunchS, levelS, noiseS, attackS, releaseS;
    juce::Label *hostLabel = nullptr, *keyDisp = nullptr, *speedLabel = nullptr, *progLabel[9] {};
    sped::KeyBtn *keyDn = nullptr, *keyUp = nullptr, *keyRs = nullptr, *findKey = nullptr, *progKey[9] {}, *modeKey = nullptr, *bankKey = nullptr,
                 *smallKey[4] {}, *clearKey = nullptr, *stopKey = nullptr, *audKey = nullptr;
    sped::Led *modeLed[3] {}, *bankLed[2] {};
    juce::Slider fader[16];
    sped::PadComp pads[16];

    int mode = 0, bank = 0, sel = 0, lastSel = -1;
    double lastChopSum = -1.0; bool lastBusy = false;
    bool audHeld = false;
    std::unique_ptr<juce::FileChooser> chooser;

    std::unique_ptr<APVTS::ButtonAttachment> monoA, bitA, keepA, memA, octA, smoothA;
    std::unique_ptr<APVTS::SliderAttachment> baseA, hostA, sbpmA, gainA, crunchA, levelA, noiseA, attackA, releaseA;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SP1200Editor)
};
