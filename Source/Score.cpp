#include "Score.h"
#include "SoundMatch.h"
#include <map>
#include <set>
#include <array>
#include <cmath>

namespace rs::score
{

// =============================================================================
//  Glyphs: drawn from simple shapes, sized in staff spaces (sp)
// =============================================================================
namespace
{
    constexpr float headW = 1.18f;   // notehead width in sp

    void addStroke (juce::Path& out, const juce::Path& centreLine, float width)
    {
        juce::Path stroked;
        juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroked, centreLine);
        out.addPath (stroked);
    }

    // a path built in sp units around (ox, oy)
    struct G
    {
        float ox, oy, sp;
        juce::Point<float> p (float x, float y) const { return { ox + x * sp, oy + y * sp }; }
    };

    juce::Path noteHead (float x, float y, float sp, int base, bool cross)
    {
        juce::Path p;
        if (cross)
        {
            juce::Path l;
            l.startNewSubPath (x + 0.1f * sp, y - 0.45f * sp); l.lineTo (x + 1.05f * sp, y + 0.45f * sp);
            l.startNewSubPath (x + 0.1f * sp, y + 0.45f * sp); l.lineTo (x + 1.05f * sp, y - 0.45f * sp);
            addStroke (p, l, 0.16f * sp);
            return p;
        }
        const float w = (base >= 32 ? 1.5f : headW) * sp, h = 0.86f * sp;
        juce::Path outer;
        outer.addEllipse (-w / 2, -h / 2, w, h);
        if (base < 32) outer.applyTransform (juce::AffineTransform::rotation (-0.35f));
        if (base >= 16)
        {
            // hollow: half notes a slanted slot, whole notes a rounder one
            juce::Path inner;
            if (base >= 32) { inner.addEllipse (-w * 0.2f, -h * 0.36f, w * 0.4f, h * 0.72f); inner.applyTransform (juce::AffineTransform::rotation (0.9f)); }
            else            { inner.addEllipse (-w * 0.42f, -h * 0.22f, w * 0.84f, h * 0.44f); inner.applyTransform (juce::AffineTransform::rotation (-0.35f)); }
            outer.addPath (inner);
            outer.setUsingNonZeroWinding (false);
        }
        outer.applyTransform (juce::AffineTransform::translation (x + (base >= 32 ? 0.75f : headW / 2) * sp, y));
        return outer;
    }

    // G clef: the curl sits on the G line (y)
    juce::Path trebleClef (float x, float y, float sp)
    {
        G g { x + 1.1f * sp, y, sp };
        juce::Path body;
        body.startNewSubPath (g.p (0.18f, 0.32f));
        body.cubicTo (g.p (-0.45f, 0.42f), g.p (-0.55f, -0.55f), g.p (0.12f, -0.62f));
        body.cubicTo (g.p (1.15f, -0.70f), g.p (1.25f, 0.95f), g.p (0.15f, 1.02f));
        body.cubicTo (g.p (-1.10f, 1.10f), g.p (-1.35f, -0.35f), g.p (-0.35f, -1.30f));
        body.cubicTo (g.p (0.35f, -1.95f), g.p (0.75f, -2.55f), g.p (0.60f, -3.55f));
        body.cubicTo (g.p (0.52f, -4.15f), g.p (0.05f, -4.20f), g.p (-0.05f, -3.55f));
        body.cubicTo (g.p (-0.15f, -2.80f), g.p (0.05f, -1.00f), g.p (0.30f, 1.60f));
        body.cubicTo (g.p (0.42f, 2.40f), g.p (0.10f, 2.75f), g.p (-0.35f, 2.55f));
        juce::Path out;
        addStroke (out, body, 0.17f * sp);
        // the thick outer bow of the curl
        juce::Path bow;
        bow.startNewSubPath (g.p (0.30f, -0.66f));
        bow.cubicTo (g.p (1.05f, -0.55f), g.p (1.12f, 0.80f), g.p (0.15f, 0.98f));
        addStroke (out, bow, 0.30f * sp);
        juce::Path bow2;
        bow2.startNewSubPath (g.p (-0.25f, 1.02f));
        bow2.cubicTo (g.p (-1.05f, 0.85f), g.p (-1.10f, -0.40f), g.p (-0.30f, -1.30f));
        addStroke (out, bow2, 0.28f * sp);
        out.addEllipse (g.p (-0.62f, 2.20f).x, g.p (-0.62f, 2.20f).y, 0.52f * sp, 0.52f * sp);
        return out;
    }

    // F clef: the dot sits on the F line (y)
    juce::Path bassClef (float x, float y, float sp)
    {
        G g { x + 0.3f * sp, y, sp };
        juce::Path out;
        out.addEllipse (g.p (-0.05f, -0.32f).x, g.p (-0.05f, -0.32f).y, 0.64f * sp, 0.64f * sp);
        juce::Path c;
        c.startNewSubPath (g.p (0.05f, -0.35f));
        c.cubicTo (g.p (0.35f, -1.10f), g.p (2.25f, -1.25f), g.p (2.35f, 0.05f));
        addStroke (out, c, 0.22f * sp);
        juce::Path c2;
        c2.startNewSubPath (g.p (2.35f, 0.0f));
        c2.cubicTo (g.p (2.40f, 1.30f), g.p (1.30f, 2.30f), g.p (0.05f, 2.85f));
        addStroke (out, c2, 0.30f * sp);
        juce::Path c3;
        c3.startNewSubPath (g.p (1.75f, 1.55f));
        c3.cubicTo (g.p (1.20f, 2.15f), g.p (0.60f, 2.55f), g.p (0.05f, 2.85f));
        addStroke (out, c3, 0.14f * sp);
        for (float dy : { -0.5f, 0.5f }) out.addEllipse (g.p (2.70f, dy - 0.17f).x, g.p (2.70f, dy - 0.17f).y, 0.34f * sp, 0.34f * sp);
        return out;
    }

    juce::Path percClef (float x, float middleY, float sp)
    {
        juce::Path p;
        p.addRectangle (x + 0.6f * sp, middleY - 1.0f * sp, 0.4f * sp, 2.0f * sp);
        p.addRectangle (x + 1.4f * sp, middleY - 1.0f * sp, 0.4f * sp, 2.0f * sp);
        return p;
    }

    juce::Path accidental (int alter, float x, float y, float sp)
    {
        juce::Path out, l;
        G g { x, y, sp };
        if (alter == 1 || alter == 2)
        {
            if (alter == 2)
            {
                l.startNewSubPath (g.p (0.0f, -0.4f)); l.lineTo (g.p (0.8f, 0.4f));
                l.startNewSubPath (g.p (0.0f, 0.4f));  l.lineTo (g.p (0.8f, -0.4f));
                addStroke (out, l, 0.22f * sp);
                return out;
            }
            l.startNewSubPath (g.p (0.25f, -1.25f)); l.lineTo (g.p (0.25f, 1.15f));
            l.startNewSubPath (g.p (0.70f, -1.35f)); l.lineTo (g.p (0.70f, 1.05f));
            addStroke (out, l, 0.11f * sp);
            juce::Path bars;
            for (float dy : { -0.42f, 0.42f })
            {
                bars.startNewSubPath (g.p (-0.05f, dy + 0.12f)); bars.lineTo (g.p (1.0f, dy - 0.12f));
            }
            addStroke (out, bars, 0.24f * sp);
        }
        else if (alter == -1 || alter == -2)
        {
            for (int i = 0; i < (alter == -2 ? 2 : 1); ++i)
            {
                G h { x + i * 0.75f * sp, y, sp };
                l.clear();
                l.startNewSubPath (h.p (0.15f, -1.75f)); l.lineTo (h.p (0.15f, 0.45f));
                addStroke (out, l, 0.12f * sp);
                juce::Path b;
                b.startNewSubPath (h.p (0.15f, -0.15f));
                b.cubicTo (h.p (0.55f, -0.65f), h.p (1.10f, -0.35f), h.p (0.80f, 0.05f));
                b.cubicTo (h.p (0.62f, 0.25f), h.p (0.40f, 0.35f), h.p (0.15f, 0.45f));
                addStroke (out, b, 0.17f * sp);
            }
        }
        else
        {
            l.startNewSubPath (g.p (0.15f, -1.3f)); l.lineTo (g.p (0.15f, 0.45f));
            l.startNewSubPath (g.p (0.75f, -0.45f)); l.lineTo (g.p (0.75f, 1.3f));
            addStroke (out, l, 0.11f * sp);
            juce::Path bars;
            bars.startNewSubPath (g.p (0.15f, -0.22f)); bars.lineTo (g.p (0.75f, -0.42f));
            bars.startNewSubPath (g.p (0.15f, 0.42f));  bars.lineTo (g.p (0.75f, 0.22f));
            addStroke (out, bars, 0.24f * sp);
        }
        return out;
    }
    float accidentalWidth (int alter) { return alter == -2 ? 1.75f : alter == 2 ? 1.0f : 1.05f; }

    // rests: x = left edge, middleY = the staff's middle line
    juce::Path restGlyph (int base, float x, float middleY, float sp)
    {
        juce::Path out;
        G g { x, middleY, sp };
        if (base >= 32) { out.addRectangle (x, middleY - 1.0f * sp, 1.2f * sp, 0.5f * sp); return out; }   // hangs from the 4th line
        if (base >= 16) { out.addRectangle (x, middleY - 0.5f * sp, 1.2f * sp, 0.5f * sp); return out; }   // sits on the middle line
        if (base >= 8)
        {
            juce::Path z;
            z.startNewSubPath (g.p (0.20f, -1.55f)); z.lineTo (g.p (0.75f, -0.85f));
            addStroke (out, z, 0.14f * sp);
            juce::Path z2;
            z2.startNewSubPath (g.p (0.75f, -0.85f)); z2.lineTo (g.p (0.25f, -0.15f));
            addStroke (out, z2, 0.34f * sp);
            juce::Path z3;
            z3.startNewSubPath (g.p (0.25f, -0.15f)); z3.lineTo (g.p (0.78f, 0.55f));
            z3.cubicTo (g.p (0.30f, 0.30f), g.p (0.05f, 0.80f), g.p (0.48f, 1.35f));
            addStroke (out, z3, 0.18f * sp);
            return out;
        }
        // eighth and shorter: a slanted stem with one hook per flag
        const int hooks = base >= 4 ? 1 : base >= 2 ? 2 : 3;
        juce::Path stem;
        const float top = -0.6f, bottom = 1.0f + (hooks - 1) * 1.0f;
        stem.startNewSubPath (g.p (1.15f, top)); stem.lineTo (g.p (0.55f, bottom));
        addStroke (out, stem, 0.13f * sp);
        for (int i = 0; i < hooks; ++i)
        {
            const float yy = top + i * 1.0f;
            const float xx = 1.15f - i * 0.375f;
            out.addEllipse (g.p (xx - 0.95f, yy - 0.05f).x, g.p (xx - 0.95f, yy - 0.05f).y, 0.42f * sp, 0.42f * sp);
            juce::Path h;
            h.startNewSubPath (g.p (xx - 0.75f, yy + 0.3f));
            h.quadraticTo (g.p (xx - 0.3f, yy + 0.45f), g.p (xx, yy));
            addStroke (out, h, 0.12f * sp);
        }
        return out;
    }

    juce::Path flagGlyph (float stemX, float stemEndY, bool up, int flags, float sp)
    {
        juce::Path out;
        const float dir = up ? 1.0f : -1.0f;
        for (int i = 0; i < flags; ++i)
        {
            const float y0 = stemEndY + dir * i * 0.8f * sp;
            juce::Path f;
            f.startNewSubPath (stemX, y0);
            f.cubicTo (stemX + 0.2f * sp, y0 + dir * 0.9f * sp, stemX + 1.3f * sp, y0 + dir * 1.2f * sp, stemX + 0.95f * sp, y0 + dir * 2.6f * sp);
            addStroke (out, f, 0.2f * sp);
        }
        return out;
    }

    juce::Path tie (float x1, float x2, float y, bool below, float sp)
    {
        const float d = below ? 1.0f : -1.0f;
        const float h = juce::jlimit (0.35f, 0.9f, (x2 - x1) / sp * 0.12f) * sp;
        juce::Path p;
        p.startNewSubPath (x1, y);
        p.cubicTo (x1 + (x2 - x1) * 0.25f, y + d * h, x2 - (x2 - x1) * 0.25f, y + d * h, x2, y);
        p.cubicTo (x2 - (x2 - x1) * 0.25f, y + d * (h - 0.18f * sp), x1 + (x2 - x1) * 0.25f, y + d * (h - 0.18f * sp), x1, y);
        p.closeSubPath();
        return p;
    }

    // Krumhansl-Kessler key profiles
    const double majorProfile[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    const double minorProfile[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    int fifthsForMajorTonic (int pc)
    {
        int f = (pc * 7) % 12;     // C 0, G 1, D 2 ... F 11
        if (f > 6) f -= 12;
        if (f == 6) f = -6;        // Gb rather than F#
        return f;
    }

    const int naturalPc[7] = { 0, 2, 4, 5, 7, 9, 11 };   // C D E F G A B
    const char* const letterNames[7] = { "C", "D", "E", "F", "G", "A", "B" };

    int drumStep (int pitch, bool& cross)
    {
        cross = false;
        switch (pitch)
        {
            case 35: case 36: return 31;                       // kick: F4
            case 38: case 40: return 35;                       // snare: C5
            case 37: case 39: cross = true; return 35;         // side stick, clap
            case 42: case 46: cross = true; return 39;         // hi-hat: G5
            case 44: cross = true; return 29;                  // pedal hat: D4
            case 49: case 57: case 55: case 52: cross = true; return 40;   // crashes: A5
            case 51: case 59: case 53: cross = true; return 38;            // ride: F5
            case 48: case 50: return 37;                       // high toms: E5
            case 45: case 47: return 36;                       // mid toms: D5
            case 43: return 33;                                // floor tom: A4
            case 41: return 32;                                // low floor tom: G4
            default: cross = true; return 37;
        }
    }
}

// =============================================================================
void GraphicsCanvas::text (const juce::String& t, float x, float baseline, float size, bool bold, bool italic, bool serif, int just)
{
    const int style = (bold ? juce::Font::bold : 0) | (italic ? juce::Font::italic : 0);
    const juce::Font f (juce::FontOptions (serif ? juce::Font::getDefaultSerifFontName() : juce::Font::getDefaultSansSerifFontName(), size, style));
    g.setFont (f);
    const float w = juce::GlyphArrangement::getStringWidth (f, t);
    const float left = just < 0 ? x : just == 0 ? x - w / 2 : x - w;
    g.drawSingleLineText (t, juce::roundToInt (left), juce::roundToInt (baseline));
}

// =============================================================================
//  PDF
// =============================================================================
class PdfDocument::PageCanvas : public Canvas
{
public:
    PageCanvas (float pageH) : h (pageH) {}
    juce::String content;

    static juce::String n (float v) { return juce::String (v, 2); }

    void setColour (juce::Colour c) override
    {
        const auto rgb = n (c.getFloatRed()) + " " + n (c.getFloatGreen()) + " " + n (c.getFloatBlue());
        content << rgb << " rg " << rgb << " RG\n";
    }
    void fillPath (const juce::Path& p) override
    {
        juce::Path::Iterator it (p);
        float lx = 0, ly = 0;
        bool any = false;
        while (it.next())
        {
            switch (it.elementType)
            {
                case juce::Path::Iterator::startNewSubPath: content << n (it.x1) << " " << n (h - it.y1) << " m\n"; lx = it.x1; ly = it.y1; break;
                case juce::Path::Iterator::lineTo:          content << n (it.x1) << " " << n (h - it.y1) << " l\n"; lx = it.x1; ly = it.y1; any = true; break;
                case juce::Path::Iterator::quadraticTo:
                {
                    const float c1x = lx + 2.0f / 3.0f * (it.x1 - lx), c1y = ly + 2.0f / 3.0f * (it.y1 - ly);
                    const float c2x = it.x2 + 2.0f / 3.0f * (it.x1 - it.x2), c2y = it.y2 + 2.0f / 3.0f * (it.y1 - it.y2);
                    content << n (c1x) << " " << n (h - c1y) << " " << n (c2x) << " " << n (h - c2y) << " " << n (it.x2) << " " << n (h - it.y2) << " c\n";
                    lx = it.x2; ly = it.y2; any = true; break;
                }
                case juce::Path::Iterator::cubicTo:
                    content << n (it.x1) << " " << n (h - it.y1) << " " << n (it.x2) << " " << n (h - it.y2) << " " << n (it.x3) << " " << n (h - it.y3) << " c\n";
                    lx = it.x3; ly = it.y3; any = true; break;
                case juce::Path::Iterator::closePath: content << "h\n"; break;
                default: break;
            }
        }
        if (any) content << (p.isUsingNonZeroWinding() ? "f\n" : "f*\n");
    }
    void fillRect (juce::Rectangle<float> r) override
    {
        content << n (r.getX()) << " " << n (h - r.getBottom()) << " " << n (r.getWidth()) << " " << n (r.getHeight()) << " re f\n";
    }
    void line (float x1, float y1, float x2, float y2, float w) override
    {
        content << n (w) << " w " << n (x1) << " " << n (h - y1) << " m " << n (x2) << " " << n (h - y2) << " l S\n";
    }
    void text (const juce::String& t, float x, float baseline, float size, bool bold, bool italic, bool serif, int just) override
    {
        const int style = (bold ? juce::Font::bold : 0) | (italic ? juce::Font::italic : 0);
        const juce::Font f (juce::FontOptions (serif ? juce::Font::getDefaultSerifFontName() : juce::Font::getDefaultSansSerifFontName(), size, style));
        const float w = juce::GlyphArrangement::getStringWidth (f, t);
        const float left = just < 0 ? x : just == 0 ? x - w / 2 : x - w;
        const int font = (serif ? 5 : 1) + (bold ? 1 : 0) + (italic ? 2 : 0);   // F1..F8, see save()
        juce::String s;
        for (auto c : t)
        {
            if (c == '(' || c == ')' || c == '\\') s << "\\" << juce::String::charToString (c);
            else if (c >= 32 && c < 256) s << juce::String::charToString (c);
            else s << "?";
        }
        content << "BT /F" << font << " " << n (size) << " Tf " << n (left) << " " << n (h - baseline) << " Td (" << s << ") Tj ET\n";
    }
private:
    float h;
};

PdfDocument::PdfDocument (float pageWidthPt, float pageHeightPt) : w (pageWidthPt), h (pageHeightPt) {}
PdfDocument::~PdfDocument() = default;

Canvas& PdfDocument::newPage()
{
    pages.push_back (std::make_unique<PageCanvas> (h));
    pages.back()->content << "1 J 1 j\n";
    return *pages.back();
}

bool PdfDocument::save (const juce::File& file, const juce::String& title) const
{
    juce::MemoryOutputStream out;
    std::vector<juce::int64> offsets;
    auto beginObj = [&] { offsets.push_back ((juce::int64) out.getPosition()); out << juce::String ((int) offsets.size()) << " 0 obj\n"; };
    auto latin1 = [] (const juce::String& t)
    {
        juce::String s;
        for (auto c : t) s << ((c == '(' || c == ')' || c == '\\') ? "\\" + juce::String::charToString (c) : (c >= 32 && c < 256 ? juce::String::charToString (c) : juce::String ("?")));
        return s;
    };

    out << "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
    const int numFonts = 8;
    const int firstPageObj = 3 + numFonts + 1;   // 1 catalog, 2 pages, 3..10 fonts, 11 info
    // 1: catalog
    beginObj(); out << "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
    // 2: pages
    beginObj();
    out << "<< /Type /Pages /Count " << (int) pages.size() << " /Kids [";
    for (int i = 0; i < (int) pages.size(); ++i) out << (firstPageObj + i * 2) << " 0 R ";
    out << "] >>\nendobj\n";
    // 3..10: the built-in fonts
    const char* names[numFonts] = { "Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique",
                                    "Times-Roman", "Times-Bold", "Times-Italic", "Times-BoldItalic" };
    for (auto* nm : names) { beginObj(); out << "<< /Type /Font /Subtype /Type1 /BaseFont /" << nm << " /Encoding /WinAnsiEncoding >>\nendobj\n"; }
    // 11: info
    beginObj(); out << "<< /Title (" << latin1 (title) << ") /Producer (RENASOUND) /Creator (RENASOUND) >>\nendobj\n";
    for (auto& pg : pages)
    {
        const auto data = pg->content.toStdString();
        beginObj();
        out << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << juce::String (w, 2) << " " << juce::String (h, 2) << "] /Resources << /Font << ";
        for (int i = 0; i < numFonts; ++i) out << "/F" << (i + 1) << " " << (3 + i) << " 0 R ";
        out << ">> >> /Contents " << ((int) offsets.size() + 1) << " 0 R >>\nendobj\n";
        beginObj();
        out << "<< /Length " << (int) data.size() << " >>\nstream\n";
        out.write (data.data(), data.size());
        out << "\nendstream\nendobj\n";
    }
    const auto xref = out.getPosition();
    out << "xref\n0 " << ((int) offsets.size() + 1) << "\n0000000000 65535 f \n";
    for (auto o : offsets) out << juce::String (o).paddedLeft ('0', 10) << " 00000 n \n";
    out << "trailer\n<< /Size " << ((int) offsets.size() + 1) << " /Root 1 0 R /Info " << (3 + numFonts) << " 0 R >>\nstartxref\n" << (juce::int64) xref << "\n%%EOF\n";
    return file.replaceWithData (out.getData(), out.getDataSize());
}

// =============================================================================
//  Parts
// =============================================================================
Part partForTrack (const Project&, const Track& t)
{
    Part part;
    part.name = t.name;
    std::vector<soundmatch::NoteInfo> forDrums;
    struct Item { MidiNote n; NoteRef r; };
    std::vector<Item> items;
    for (auto& c : t.clips)
    {
        if (c->type != Clip::Type::Midi) continue;
        for (int i = 0; i < (int) c->notes.size(); ++i)
        {
            auto n = c->notes[(size_t) i];
            if (n.start < 0 || n.start >= c->lengthBeats) continue;
            n.length = juce::jmin (n.length, c->lengthBeats - n.start);
            n.start += c->startBeat;
            items.push_back ({ n, { c->id, i } });
            forDrums.push_back ({ n.pitch, n.start, n.length, n.velocity });
        }
    }
    std::sort (items.begin(), items.end(), [] (auto& a, auto& b) { return a.n.start < b.n.start || (a.n.start == b.n.start && a.n.pitch < b.n.pitch); });
    for (auto& it : items) { part.notes.push_back (it.n); part.refs.push_back (it.r); }
    const auto type = t.instrument != nullptr ? t.instrument->type : juce::String();
    part.drums = type == "builtin:drums" || type == "builtin:drummachine" || soundmatch::notesLookLikeDrums (forDrums);
    return part;
}

juce::String transposeName (int semitones)
{
    switch (semitones)
    {
        case 0:  return "Concert pitch";
        case 2:  return "Bb instrument (trumpet, clarinet, tenor sax)";
        case 9:  return "Eb instrument (alto sax)";
        case 14: return "Bb tenor sax / bass clarinet";
        case 21: return "Eb baritone sax";
        case 7:  return "F instrument (horn)";
        case 12: return "Octave up (guitar, bass)";
        default: return (semitones > 0 ? "+" : "") + juce::String (semitones) + " semitones";
    }
}

// =============================================================================
//  Engraving
// =============================================================================
namespace
{
    int drumPitchForStep (int step)
    {
        switch (step)
        {
            case 31: return 36; case 35: return 38; case 39: return 42; case 29: return 44; case 40: return 49;
            case 38: return 51; case 37: return 48; case 36: return 45; case 33: return 43; case 32: return 41;
            default: return step < 31 ? 36 : step > 39 ? 49 : 38;
        }
    }

    juce::String dynamicFor (float v)
    {
        if (v < 0.22f) return "pp";
        if (v < 0.38f) return "p";
        if (v < 0.54f) return "mp";
        if (v < 0.70f) return "mf";
        if (v < 0.86f) return "f";
        return "ff";
    }
}

Engraver::Engraver (const Part& p, const Options& o, int beatsPerBar, double tempo, double songEndBeat)
    : part (p), opt (o), bpb (juce::jlimit (1, 16, beatsPerBar)), bpm (tempo)
{
    double end = songEndBeat;
    for (auto& n : part.notes) end = std::max (end, n.start + n.length);
    numBars_ = juce::jmax (1, (int) std::ceil (end / bpb - 1.0e-6));
    build();
}

int Engraver::tripletBeats() const { return (int) std::count (tripletBeat.begin(), tripletBeat.end(), true); }

void Engraver::spell (int pitch, int& step, int& alter) const
{
    const int pc = ((pitch % 12) + 12) % 12;
    int bestLetter = 0, bestAlter = 99;
    for (int l = 0; l < 7; ++l)
        if (((naturalPc[l] + keyAlter[l]) % 12 + 12) % 12 == pc) { bestLetter = l; bestAlter = keyAlter[l]; break; }
    if (bestAlter == 99)
    {
        for (int l = 0; l < 7; ++l)
            if (naturalPc[l] == pc) { bestLetter = l; bestAlter = 0; }
        if (bestAlter == 99)
        {
            const bool flats = keyFifths_ < 0;
            for (int l = 0; l < 7; ++l)
                if ((naturalPc[l] + (flats ? -1 : 1) + 12) % 12 == pc) { bestLetter = l; bestAlter = flats ? -1 : 1; }
        }
    }
    alter = bestAlter;
    const int natural = pitch - alter;
    const int octave = (int) std::floor (natural / 12.0) - 1;
    step = octave * 7 + bestLetter;
}

int Engraver::staffClef (int s) const
{
    if (clef_ == 3) return s == 0 ? 1 : 2;
    return clef_;
}

int Engraver::bottomStep (int s) const { return staffClef (s) == 2 ? 18 : 30; }

void Engraver::build()
{
    struct WN { int pitch; double start, len; float vel; int idx; juce::String lyric; };
    std::vector<WN> written;
    for (int i = 0; i < (int) part.notes.size(); ++i)
    {
        const auto& n = part.notes[(size_t) i];
        int p = n.pitch;
        if (! part.drums) p = juce::jlimit (0, 127, p + opt.transpose + (opt.clef == 4 ? 12 : 0));
        written.push_back ({ p, n.start, n.length, n.velocity, i, opt.lyrics ? n.lyric : juce::String() });
    }

    // ---- clef ----
    if (part.drums || opt.clef == 5) clef_ = 5;
    else if (opt.clef >= 1 && opt.clef <= 3) clef_ = opt.clef;
    else if (opt.clef == 4) clef_ = 1;
    else if (written.empty()) clef_ = 1;
    else
    {
        std::vector<int> ps;
        int lo = 127, hi = 0;
        for (auto& n : written) { ps.push_back (n.pitch); lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); }
        std::nth_element (ps.begin(), ps.begin() + (long) ps.size() / 2, ps.end());
        const int median = ps[ps.size() / 2];
        int below = 0, above = 0;
        for (int p : ps) { if (p < 57) ++below; if (p > 64) ++above; }
        if (below > (int) ps.size() / 8 && above > (int) ps.size() / 8 && hi - lo > 19) clef_ = 3;
        else clef_ = median >= 57 ? 1 : 2;
    }
    staffCount = clef_ == 3 ? 2 : 1;

    // ---- key ----
    if (clef_ == 5) keyFifths_ = 0;
    else if (opt.key != 99) keyFifths_ = juce::jlimit (-7, 7, opt.key);
    else
    {
        std::array<double, 12> chroma {};
        double total = 0;
        for (auto& n : written) { chroma[(size_t) (n.pitch % 12)] += std::min (n.len, 4.0); total += std::min (n.len, 4.0); }
        double best = -2; int bestKey = 0; bool bestMinor = false;
        if (total > 0)
            for (int k = 0; k < 12; ++k)
                for (int m = 0; m < 2; ++m)
                {
                    const double* prof = m ? minorProfile : majorProfile;
                    double mx = total / 12, my = 0, sxy = 0, sxx = 0, syy = 0;
                    for (int i = 0; i < 12; ++i) my += prof[i];
                    my /= 12;
                    for (int i = 0; i < 12; ++i)
                    {
                        const double x = chroma[(size_t) ((i + k) % 12)] - mx, y = prof[i] - my;
                        sxy += x * y; sxx += x * x; syy += y * y;
                    }
                    const double c = sxx > 0 ? sxy / std::sqrt (sxx * syy) : 0;
                    if (c > best) { best = c; bestKey = k; bestMinor = m == 1; }
                }
        keyFifths_ = total > 0 && best > 0.3 ? fifthsForMajorTonic (bestMinor ? (bestKey + 3) % 12 : bestKey) : 0;
    }
    std::fill (std::begin (keyAlter), std::end (keyAlter), 0);
    static const int sharpOrder[7] = { 3, 0, 4, 1, 5, 2, 6 }, flatOrder[7] = { 6, 2, 5, 1, 4, 0, 3 };
    for (int i = 0; i < std::abs (keyFifths_); ++i) keyAlter[keyFifths_ > 0 ? sharpOrder[i] : flatOrder[i]] = keyFifths_ > 0 ? 1 : -1;

    // ---- swing: long-short eighths (on the triplet's 2/3) are written as even eighths, with "Swing" on top ----
    auto frac = [] (double x) { return x - std::floor (x); };
    {
        int swung = 0, even = 0;
        for (auto& n : written)
        {
            const double f = frac (n.start);
            if (f > 0.6 && f < 0.73) ++swung;
            else if (f > 0.44 && f < 0.56) ++even;
        }
        swing_ = opt.swing == 1 || (opt.swing == 2 && swung >= 4 && swung > 2 * even);
        if (swing_)
            for (auto& n : written)
            {
                auto straighten = [&] (double x) { const double f = frac (x); return (f > 0.55 && f < 0.8) ? std::floor (x) + 0.5 : x; };
                const double e = straighten (n.start + n.len);
                n.start = straighten (n.start);
                n.len = std::max (0.05, e - n.start);
            }
    }

    // ---- articulations: short notes with space after them are staccato, notes played harder than their neighbours accented ----
    noteMarks_.assign (part.notes.size(), 0);
    slurs.clear();
    {
        std::vector<double> onsets;
        for (auto& n : written) onsets.push_back (n.start);
        std::sort (onsets.begin(), onsets.end());
        auto nextOnset = [&] (double t) { auto it = std::upper_bound (onsets.begin(), onsets.end(), t + 1.0e-3); return it != onsets.end() ? *it : 1.0e9; };
        if (opt.articulations && clef_ != 5)
            for (auto& n : written)
            {
                const double gap = nextOnset (n.start) - n.start;
                if (gap <= 1.0 + 1.0e-6 && gap > 0.12 && n.len <= 0.4 * gap)
                {
                    noteMarks_[(size_t) n.idx] |= staccato;
                    n.len = gap;   // written as the full value, with a dot
                }
            }
        if (opt.articulations)
            for (auto& n : written)
            {
                float sum = 0; int count = 0;
                for (auto& o : written)
                    if (o.idx != n.idx && std::abs (o.start - n.start) <= 2.0 && std::abs (o.start - n.start) > 1.0e-3) { sum += o.vel; ++count; }
                if (count >= 2 && n.vel >= sum / count + 0.18f && n.vel >= 0.55f) noteMarks_[(size_t) n.idx] |= accent;
            }

        // slurs: three or more single notes in a row, each held until the next one starts
        if (opt.slurs && clef_ != 5)
            for (int st = 0; st < (clef_ == 3 ? 2 : 1); ++st)
            {
                std::vector<const WN*> line;
                for (auto& n : written) if (clef_ != 3 || ((st == 0) == (n.pitch >= 60))) line.push_back (&n);
                std::sort (line.begin(), line.end(), [] (auto* a, auto* b) { return a->start < b->start; });
                std::map<long, int> perStart;
                for (auto* n : line) ++perStart[std::lround (n->start * 1000)];
                std::vector<const WN*> cur;
                auto flush = [&]
                {
                    if (cur.size() >= 3)
                    {
                        std::vector<int> members;
                        for (auto* n : cur) { members.push_back (n->idx); noteMarks_[(size_t) n->idx] |= slurred; }
                        slurs.push_back (members);
                    }
                    cur.clear();
                };
                for (auto* n : line)
                {
                    const bool single = perStart[std::lround (n->start * 1000)] == 1;
                    if (! cur.empty())
                    {
                        const auto* a = cur.back();
                        const double step = n->start - a->start;
                        const bool joined = single && step > 1.0e-3 && step <= 4.0 && a->pitch != n->pitch
                                         && a->start + a->len >= n->start - std::max (0.02, 0.03 * step)
                                         && (noteMarks_[(size_t) a->idx] & staccato) == 0
                                         && n->start - cur.front()->start < (double) bpb;   // a phrase of up to a bar
                        if (! joined) flush();
                    }
                    if (single && (noteMarks_[(size_t) n->idx] & staccato) == 0) cur.push_back (n);
                    else flush();
                }
                flush();
            }
    }

    // ---- triplets: beat by beat, does the triplet grid fit the notes better than the straight one? ----
    const int bt = barTicks();
    const int totalTicks = numBars_ * bt;
    const int gS = juce::jlimit (3, 24, opt.grid * 3);   // the straight grid in ticks
    const int gT = gS <= 3 ? 4 : 8;                      // the triplet grid
    const int numBeats = numBars_ * bpb;
    tripletBeat.assign ((size_t) numBeats + 1, false);
    if (opt.triplets && clef_ != 5)
    {
        std::vector<std::vector<double>> points ((size_t) numBeats + 1);
        for (auto& n : written)
            for (double x : { n.start, n.start + n.len })
            {
                const int b = (int) std::floor (x + 1.0e-6);
                if (b >= 0 && b < numBeats && frac (x + 1.0e-6) > 0.02) points[(size_t) b].push_back ((x - b) * Q);
            }
        for (int b = 0; b < numBeats; ++b)
        {
            const auto& pts = points[(size_t) b];
            if (pts.size() < 2) continue;
            double errS = 0, errT = 0, worstS = 0;
            for (double t : pts)
            {
                const double es = std::abs (t - std::round (t / gS) * gS), et = std::abs (t - std::round (t / gT) * gT);
                errS += es; errT += et; worstS = std::max (worstS, es);
            }
            tripletBeat[(size_t) b] = errT * 1.5 + 0.2 < errS && worstS > gS * 0.25;
        }
    }
    auto quant = [&] (double beatPos)
    {
        const int b = (int) std::floor (beatPos + 1.0e-6);
        const int g = (b >= 0 && b < numBeats && tripletBeat[(size_t) b]) ? gT : gS;
        return (int) std::lround (beatPos * Q / g) * g;
    };

    // ---- staves, voices, and the timeline of each voice ----
    std::vector<Bar> built ((size_t) numBars_);
    for (int b = 0; b < numBars_; ++b) built[(size_t) b].index = b;

    for (int s = 0; s < staffCount; ++s)
    {
        struct Chord { std::vector<std::pair<int, int>> pitches; int end = 0; };   // (pitch, note index)
        std::map<int, Chord> voices[2];
        {
            // notes starting together and ending together are one chord; a chord still sounding when another
            // starts goes to a second voice (stems down) so each keeps its own rhythm
            struct Group { int start, end; std::vector<std::pair<int, int>> pitches; };
            std::map<std::pair<int, int>, Group> groups;
            for (auto& n : written)
            {
                if (staffCount == 2 && ((s == 0) != (n.pitch >= 60))) continue;
                const int st = quant (n.start);
                int en = clef_ == 5 ? totalTicks : quant (n.start + n.len);
                if (en <= st) en = st + (tripletBeat[(size_t) juce::jlimit (0, numBeats, st / Q)] ? gT : gS);
                if (st < 0 || st >= totalTicks) continue;
                en = std::min (en, totalTicks);
                auto& g = groups[{ st, clef_ == 5 ? totalTicks : en }];
                g.start = st; g.end = en;
                g.pitches.push_back ({ n.pitch, n.idx });
            }
            std::vector<Group> sorted;
            for (auto& [k, g] : groups) sorted.push_back (g);
            std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b)
            {
                if (a.start != b.start) return a.start < b.start;
                int ta = 0, tb = 0;
                for (auto& p : a.pitches) ta = std::max (ta, p.first);
                for (auto& p : b.pitches) tb = std::max (tb, p.first);
                return ta > tb;   // the higher chord first: it's the upper voice
            });
            // notes of one chord let go at slightly different times are still one chord
            for (size_t k = 0; k + 1 < sorted.size();)
            {
                auto& a = sorted[k];
                auto& b = sorted[k + 1];
                const int la = a.end - a.start, lb = b.end - b.start;
                if (a.start == b.start && std::abs (a.end - b.end) <= std::max (gS, std::min (la, lb) / 4))
                {
                    a.end = std::max (a.end, b.end);
                    for (auto& p : b.pitches) a.pitches.push_back (p);
                    sorted.erase (sorted.begin() + (long) k + 1);
                }
                else ++k;
            }
            int vEnd[2] = { 0, 0 }, lastStart[2] = { -1, -1 }, lastTop[2] = { 0, 0 };
            auto topOf = [] (const Group& g) { int t = 0; for (auto& p : g.pitches) t = std::max (t, p.first); return t; };
            for (auto& g : sorted)
            {
                int v = 0;
                if (clef_ != 5)
                {
                    if (g.start >= vEnd[0] - gS) v = 0;   // (a slight overlap is just legato playing)
                    else if (g.start >= vEnd[1])
                    {
                        v = 1;
                        // a line moving above a held chord: the moving line is the upper voice, the chord steps down
                        if (topOf (g) > lastTop[0] && lastStart[0] >= 0 && voices[0].count (lastStart[0]) && vEnd[1] <= lastStart[0])
                        {
                            voices[1][lastStart[0]] = voices[0][lastStart[0]];
                            voices[0].erase (lastStart[0]);
                            vEnd[1] = voices[1][lastStart[0]].end; lastStart[1] = lastStart[0]; lastTop[1] = lastTop[0];
                            vEnd[0] = 0;
                            for (auto& [st, ch] : voices[0]) vEnd[0] = std::max (vEnd[0], ch.end);
                            v = 0;
                        }
                    }
                    else v = 0;   // a third line: joins the upper voice
                }
                auto& c = voices[v][g.start];
                for (auto& p : g.pitches) c.pitches.push_back (p);
                c.end = std::max (c.end, g.end);
                vEnd[v] = std::max (vEnd[v], c.end);
                lastStart[v] = g.start;
                lastTop[v] = std::max (topOf (g), lastStart[v] == g.start ? lastTop[v] : 0);
                lastTop[v] = topOf (g);
            }
        }

        for (int v = 0; v < 2; ++v)
        {
            if (voices[v].empty()) continue;
            struct Seg { int start, end; std::vector<std::pair<int, int>> pitches; };
            std::vector<Seg> segs;
            int cursor = 0;
            for (auto it = voices[v].begin(); it != voices[v].end(); ++it)
            {
                const int st = it->first;
                auto next = std::next (it);
                const int nextStart = next != voices[v].end() ? next->first : totalTicks;
                int en = std::min (it->second.end, nextStart);
                // a long note let go a sixteenth early is played legato: hold it to the next note / bar line
                const int barEnd = (st / bt + 1) * bt;
                const int target = std::min (nextStart, barEnd);
                if (en - st >= Q && target > en && target - en <= 6) en = target;
                if (st > cursor) segs.push_back ({ cursor, st, {} });
                segs.push_back ({ st, en, it->second.pitches });
                cursor = en;
            }
            if (cursor < totalTicks) segs.push_back ({ cursor, totalTicks, {} });

            for (auto& sg : segs)
            {
                const bool isNote = ! sg.pitches.empty();
                struct Piece { int bar, tick, len; bool tuplet; };
                std::vector<Piece> pieces;
                for (int t = sg.start; t < sg.end;)
                {
                    const int bar = t / bt;
                    int p = t % bt;
                    const int stop = std::min (sg.end - bar * bt, bt);
                    while (p < stop)
                    {
                        const int remaining = stop - p;
                        const int beat = bar * bpb + p / Q;
                        const int inBeat = p % Q;
                        int v = 0;
                        bool tup = false;
                        if (tripletBeat[(size_t) beat] && ! (inBeat == 0 && remaining >= Q))
                        {
                            // inside a triplet beat: triplet quarters, eighths, sixteenths, never past the beat
                            const int toBeatEnd = Q - inBeat;
                            for (int cand : { 16, 8, 4 })
                                if (cand <= remaining && cand <= toBeatEnd && inBeat % (cand == 16 ? 8 : cand) == 0) { v = cand; break; }
                            if (v == 0) v = std::min (remaining, toBeatEnd);
                            tup = true;
                        }
                        else
                        {
                            static const int values[] = { 96, 72, 48, 36, 24, 18, 12, 9, 6, 3 };
                            for (int cand : values)
                            {
                                if (cand > remaining || p + cand > bt) continue;
                                bool ok;
                                if (cand == 96)      ok = p == 0;
                                else if (cand == 72) ok = p == 0 && isNote;
                                else if (cand == 48) ok = p % 48 == 0;
                                else if (cand == 36) ok = p % 48 == 0 && isNote;
                                else if (cand == 24) ok = p % 24 == 0;
                                else if (cand == 18) ok = p % 24 == 0 && isNote;
                                else if (cand == 12) ok = p % 12 == 0;
                                else if (cand == 9)  ok = p % 12 == 0 && isNote;
                                else if (cand == 6)  ok = p % 6 == 0;
                                else                 ok = p % 3 == 0;
                                if (cand < Q && (p % Q) + cand > Q) ok = false;   // short values don't cross the beat
                                // long values may cover whole triplet beats, but not start or stop inside one
                                if (ok && cand >= Q)
                                    for (int b2 = beat; b2 < beat + cand / Q; ++b2) if (tripletBeat[(size_t) b2] && (p % Q) != 0) ok = false;
                                if (ok) { v = cand; break; }
                            }
                            if (v == 0) v = std::min (remaining, 3);
                        }
                        pieces.push_back ({ bar, p, v, tup });
                        p += v;
                    }
                    t = bar * bt + p;
                }
                for (size_t i = 0; i < pieces.size(); ++i)
                {
                    Event e;
                    e.tick = pieces[i].tick;
                    e.dur = pieces[i].len;
                    e.tuplet = pieces[i].tuplet;
                    e.voice = v;
                    if (e.tuplet) { e.base = e.dur * 3 / 2; e.dotted = false; }
                    else
                    {
                        e.dotted = e.dur == 72 || e.dur == 36 || e.dur == 18 || e.dur == 9;
                        e.base = e.dotted ? e.dur * 2 / 3 : e.dur;
                    }
                    e.rest = ! isNote;
                    for (auto& [pitch, idx] : sg.pitches)
                    {
                        Head h;
                        h.pitch = pitch;
                        h.note = idx;
                        if (clef_ == 5) h.step = drumStep (pitch, h.cross);
                        else spell (pitch, h.step, h.alter);
                        h.tiedFromPrev = i > 0 && clef_ != 5;
                        h.tieToNext = i + 1 < pieces.size() && clef_ != 5;
                        if (i == 0) { h.lyric = written[(size_t) idx].lyric; h.marks = noteMarks_[(size_t) idx] & (staccato | accent); }
                        bool dup = false;
                        for (auto& o : e.heads) if (o.step == h.step) dup = true;
                        if (! dup) e.heads.push_back (h);
                    }
                    std::sort (e.heads.begin(), e.heads.end(), [] (auto& a, auto& b) { return a.step < b.step; });
                    auto& bar = built[(size_t) pieces[i].bar];
                    if (! e.rest) bar.empty = false;
                    bar.staff[s].push_back (e);
                    if (clef_ == 5 && ! e.rest) break;   // a drum hit: just the hit
                }
            }
        }
    }

    // drum hits: silence between them is written as rests
    if (clef_ == 5)
        for (auto& bar : built)
        {
            auto& ev = bar.staff[0];
            std::vector<Event> hitsInBar;
            for (auto& e : ev) if (! e.rest) hitsInBar.push_back (e);
            std::sort (hitsInBar.begin(), hitsInBar.end(), [] (auto& a, auto& b) { return a.tick < b.tick; });
            std::vector<Event> fixed;
            auto restsBetween = [&] (int from, int to)
            {
                for (int p = from; p < to;)
                {
                    static const int values[] = { 96, 48, 24, 12, 6, 3 };
                    int v = 3;
                    for (int cand : values)
                        if (p + cand <= to && p % cand == 0 && (cand >= Q || (p % Q) + cand <= Q)) { v = cand; break; }
                    Event r; r.tick = p; r.dur = v; r.base = v; r.rest = true;
                    fixed.push_back (r);
                    p += v;
                }
            };
            int cursor = 0;
            for (size_t i = 0; i < hitsInBar.size(); ++i)
            {
                auto h = hitsInBar[i];
                if (h.tick < cursor) continue;
                restsBetween (cursor, h.tick);
                const int next = i + 1 < hitsInBar.size() ? hitsInBar[i + 1].tick : bt;
                if (h.tick + h.dur > next)
                {
                    static const int values[] = { 96, 48, 24, 12, 6, 3 };
                    for (int cand : values)
                        if (h.tick + cand <= next && h.tick % cand == 0 && (cand >= Q || (h.tick % Q) + cand <= Q)) { h.dur = h.base = cand; h.dotted = false; break; }
                }
                fixed.push_back (h);
                cursor = h.tick + h.dur;
            }
            if (! hitsInBar.empty()) restsBetween (cursor, bt);
            ev = fixed;
        }

    // ---- per bar: drop a second voice where it has nothing to say, accidentals once per bar ----
    hasLyrics = false;
    for (auto& bar : built)
        for (int s = 0; s < staffCount; ++s)
        {
            auto& ev = bar.staff[s];
            bool notes[2] = { false, false };
            for (auto& e : ev) if (! e.rest) notes[e.voice] = true;
            if (! notes[1]) ev.erase (std::remove_if (ev.begin(), ev.end(), [] (auto& e) { return e.voice == 1; }), ev.end());
            bar.twoVoices[s] = notes[1];
            std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.tick < b.tick; });

            std::map<int, int> state;
            for (auto& e : ev)
                for (auto& h : e.heads)
                {
                    if (h.lyric.isNotEmpty()) hasLyrics = true;
                    if (clef_ == 5 || h.tiedFromPrev) continue;
                    const int letter = ((h.step % 7) + 7) % 7;
                    const int current = state.count (h.step) ? state[h.step] : keyAlter[letter];
                    if (h.alter != current) { h.showAccidental = true; state[h.step] = h.alter; }
                }
            if (! notes[0] && ! notes[1])
            {
                ev.clear();
                Event r; r.tick = 0; r.dur = bt; r.base = 96; r.rest = true; r.barRest = true;
                ev.push_back (r);
            }
        }

    // ---- dynamics: from how hard the notes are played, bar by bar ----
    hasDynamics = false;
    if (opt.dynamics && ! written.empty())
    {
        juce::String current;
        for (int b = 0; b < numBars_; ++b)
        {
            std::vector<std::pair<double, float>> vs;   // (time, velocity)
            for (auto& n : part.notes)
                if (n.start >= b * bpb - 1.0e-6 && n.start < (b + 1) * bpb - 1.0e-6) vs.push_back ({ n.start, n.velocity });
            if (vs.empty()) continue;
            std::sort (vs.begin(), vs.end());
            float sum = 0;
            for (auto& v : vs) sum += v.second;
            const auto mark = dynamicFor (sum / (float) vs.size());
            auto& bar = built[(size_t) b];
            if (mark != current)
            {
                bar.dynamic = mark;
                bar.dynamicTick = juce::jlimit (0, bt - 1, (int) std::lround ((vs.front().first - b * bpb) * Q));
                current = mark;
                hasDynamics = true;
            }
            if (vs.size() >= 4 && clef_ != 5)
            {
                const size_t third = vs.size() / 3;
                float a = 0, z = 0;
                for (size_t i = 0; i < third; ++i) { a += vs[i].second; z += vs[vs.size() - 1 - i].second; }
                const float diff = (z - a) / (float) third;
                bar.hairpin = diff > 0.18f ? 1 : diff < -0.18f ? -1 : 0;
                if (bar.hairpin != 0) hasDynamics = true;
            }
        }
    }

    bars = std::move (built);
    merged = false;
}

void Engraver::mergeRests()
{
    // runs of empty bars become multi-bar rests (not where a chord symbol has to be shown)
    merged = true;
    std::vector<Bar> built = std::move (bars);
    bars.clear();
    for (size_t i = 0; i < built.size();)
    {
        if (opt.multiRests && built[i].empty && built[i].chords.empty())
        {
            size_t j = i;
            while (j < built.size() && built[j].empty && built[j].chords.empty()) ++j;
            if (j - i >= 2)
            {
                Bar m = built[i];
                m.multiRest = (int) (j - i);
                bars.push_back (m);
                i = j;
                continue;
            }
        }
        bars.push_back (built[i]);
        ++i;
    }
}

// ---- chord symbols ------------------------------------------------------------
namespace
{
    struct ChordType { const char* suffix; std::vector<int> tones; float extra; };
    const std::vector<ChordType>& chordTypes()
    {
        static const std::vector<ChordType> t = {
            { "", { 0, 4, 7 }, 0.0f }, { "m", { 0, 3, 7 }, 0.0f }, { "7", { 0, 4, 7, 10 }, 0.08f }, { "maj7", { 0, 4, 7, 11 }, 0.08f },
            { "m7", { 0, 3, 7, 10 }, 0.08f }, { "6", { 0, 4, 7, 9 }, 0.1f }, { "m6", { 0, 3, 7, 9 }, 0.1f }, { "dim", { 0, 3, 6 }, 0.05f },
            { "m7b5", { 0, 3, 6, 10 }, 0.1f }, { "aug", { 0, 4, 8 }, 0.08f }, { "sus4", { 0, 5, 7 }, 0.05f }, { "sus2", { 0, 2, 7 }, 0.06f },
            { "5", { 0, 7 }, 0.12f } };
        return t;
    }
    const char* const sharpNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const char* const flatNames[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

}

// "Am7/G" moved by some semitones (for transposing instruments)
juce::String transposeChordSymbol (const juce::String& text, int semis, bool flats)
    {
        if (semis == 0 || text.isEmpty() || text == "-") return text;
        auto moveRoot = [&] (const juce::String& part)
        {
            if (part.isEmpty()) return part;
            const auto letter = juce::CharacterFunctions::toUpperCase (part[0]);
            if (letter < 'A' || letter > 'G') return part;
            static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };
            int pc = base[letter - 'A'], len = 1;
            if (part.length() > 1 && (part[1] == '#' || part[1] == 'b')) { pc += part[1] == '#' ? 1 : -1; len = 2; }
            pc = ((pc + semis) % 12 + 12) % 12;
            return juce::String (flats ? flatNames[pc] : sharpNames[pc]) + part.substring (len);
        };
        const int slash = text.indexOfChar ('/');
    if (slash > 0) return moveRoot (text.substring (0, slash)) + "/" + moveRoot (text.substring (slash + 1));
    return moveRoot (text);
}

void Engraver::setHarmony (const std::vector<MidiNote>& songNotes, const std::map<double, juce::String>& typed)
{
    hasChords = false;
    for (auto& b : bars) b.chords.clear();
    if (! opt.chords || clef_ == 5) return;
    const double step = chordStep();
    const bool flats = keyFifths_ < 0;
    const int shift = opt.transpose;   // chord symbols follow the written key (not guitar's octave)
    juce::String prev;
    for (auto& bar : bars)
    {
        if (bar.multiRest > 1) { prev.clear(); continue; }
        bool typedInBar = false;
        for (double w = 0; w < bpb - 1.0e-9; w += step)
        {
            const double b0 = bar.index * bpb + w, b1 = b0 + step;
            juce::String text;

            // typed symbols win over found ones inside their window
            std::vector<std::pair<double, juce::String>> mine;
            for (auto it = typed.lower_bound (b0 - 1.0e-6); it != typed.end() && it->first < b1 - 1.0e-6; ++it) mine.push_back (*it);
            if (typedInBar && mine.empty()) continue;   // a typed symbol (or "-") holds until the bar line
            if (! mine.empty())
            {
                typedInBar = true;
                for (auto& [beat, t] : mine)
                {
                    if (t == "-" || t.isEmpty()) { prev.clear(); continue; }
                    const auto shown = transposeChordSymbol (t, shift, flats);
                    bar.chords.push_back ({ (int) std::lround ((beat - bar.index * bpb) * Q), shown });
                    prev = shown;
                    hasChords = true;
                }
                continue;
            }

            float wgt[12] {};
            float total = 0;
            int bass = 999;
            for (auto& n : songNotes)
            {
                const double ov = std::min (n.start + n.length, b1) - std::max (n.start, b0);
                if (ov <= 0) continue;
                const int p = n.pitch + shift;
                const float v = (float) ov * (0.5f + 0.5f * n.velocity);
                wgt[((p % 12) + 12) % 12] += v;
                total += v;
                if (ov > 0.25 * step) bass = std::min (bass, p);
            }
            if (total < 0.25f * (float) step) { prev.clear(); continue; }
            float maxW = 0;
            for (float v : wgt) maxW = std::max (maxW, v);
            float best = -1.0e9f;
            int bestRoot = -1; const ChordType* bestType = nullptr;
            for (int r = 0; r < 12; ++r)
                for (auto& ct : chordTypes())
                {
                    float in = 0;
                    bool has[12] {};
                    for (int tn : ct.tones) { in += wgt[(r + tn) % 12]; has[(r + tn) % 12] = true; }
                    if (wgt[r] <= 0) continue;
                    // the third (or the sus / power note) has to be there too
                    if (ct.tones.size() >= 2 && wgt[(r + ct.tones[1]) % 12] <= 0.05f * maxW) continue;
                    float out = 0;
                    for (int k = 0; k < 12; ++k) if (! has[k]) out += wgt[k];
                    float score = in - 0.8f * out - ct.extra * total;
                    if (bass < 999 && bass % 12 == r) score += 0.15f * total;
                    if (score > best) { best = score; bestRoot = r; bestType = &ct; }
                }
            if (bestType == nullptr) { prev.clear(); continue; }
            text = juce::String (flats ? flatNames[bestRoot] : sharpNames[bestRoot]) + bestType->suffix;
            // an inversion worth reading: the third or the seventh in the bass (a fifth in the bass is just a bass line)
            if (bass < 999 && bass % 12 != bestRoot)
                for (size_t ti = 1; ti < bestType->tones.size(); ++ti)
                    if ((bestRoot + bestType->tones[ti]) % 12 == bass % 12 && bestType->tones[ti] != 7)
                    { text << "/" << (flats ? flatNames[bass % 12] : sharpNames[bass % 12]); break; }
            if (text != prev)
            {
                bar.chords.push_back ({ (int) std::lround (w * Q), text });
                prev = text;
                hasChords = true;
            }
        }
    }
}

int Engraver::numChordSymbols() const
{
    int n = 0;
    for (auto& b : bars) n += (int) b.chords.size();
    return n;
}

float Engraver::aboveRoom() const { return hasChords ? 3.0f * spec.staffSpace : 0.0f; }

float Engraver::xForTick (const PlacedBar& pb, double inBar) const
{
    const double bt = barTicks();
    if (pb.slots.empty()) return pb.x + (float) (inBar / bt) * pb.width;
    float prevX = pb.x + 1.0f * spec.staffSpace; double prevT = 0;
    for (auto& sl : pb.slots)
    {
        if (sl.tick >= inBar - 1.0e-9)
            return sl.tick <= inBar + 1.0e-9 ? sl.x : prevX + (float) ((inBar - prevT) / std::max (1.0e-9, sl.tick - prevT)) * (sl.x - prevX);
        prevX = sl.x; prevT = sl.tick;
    }
    return prevX + (float) ((inBar - prevT) / std::max (1.0, bt - prevT)) * (pb.x + pb.width - prevX);
}

bool Engraver::chordSlotAt (juce::Point<float> p, double& beat, juce::String& shown, juce::Rectangle<float>& area) const
{
    if (clef_ == 5) return false;
    const float sp = spec.staffSpace;
    const double step = chordStep();
    for (auto& sys : systems)
    {
        if (p.y < sys.chordY - 3.5f * sp || p.y > sys.y + 0.5f * sp) continue;
        for (auto& pb : sys.bars)
        {
            if (p.x < pb.x || p.x >= pb.x + pb.width) continue;
            const auto& bar = bars[(size_t) pb.bar];
            if (bar.multiRest > 1) return false;
            // the window under the click: the one whose start is nearest to the left
            int w = 0;
            for (int k = 0; k * step < bpb - 1.0e-9; ++k)
                if (xForTick (pb, k * step * Q) - 1.0f * sp <= p.x) w = k;
            const double inBar = w * step;
            beat = bar.index * bpb + inBar;
            shown = {};
            for (auto& [tick, t] : bar.chords) if (std::abs (tick - inBar * Q) < 1.0) shown = t;
            const float x = xForTick (pb, inBar * Q);
            area = { x - 0.3f * sp, sys.chordY - 2.4f * sp, 9.0f * sp, 3.0f * sp };
            return true;
        }
    }
    return false;
}

juce::String Engraver::partLabel() const
{
    juce::String s = part.name;
    if (opt.transpose != 0 && ! part.drums) s << " (" << transposeName (opt.transpose).upToFirstOccurrenceOf (" (", false, false) << ")";
    return s;
}

float Engraver::staffGap() const { return (7.0f + (hasLyrics ? 3.0f : 0.0f)) * spec.staffSpace; }

float Engraver::belowRoom() const
{
    if (staffCount == 2) return 0;
    return ((hasLyrics ? 3.4f : 0.0f) + (hasDynamics ? 3.0f : 0.0f)) * spec.staffSpace;
}

float Engraver::systemHeight() const
{
    return 4.0f * spec.staffSpace + (staffCount == 2 ? staffGap() + 4.0f * spec.staffSpace : 0.0f);
}

float Engraver::lyricY (int, float staffTop) const { return sysLyricY > 0 ? sysLyricY : staffTop + 7.4f * spec.staffSpace; }

float Engraver::dynamicY (int, float staffTop) const
{
    if (sysDynamicY > 0) return sysDynamicY;
    return staffTop + ((staffCount == 1 && hasLyrics) ? 10.6f : 7.6f) * spec.staffSpace;
}

float Engraver::headerWidthFor (bool first) const
{
    const float sp = spec.staffSpace;
    float w = (staffCount == 2 ? 1.6f : 0.0f) * sp + 4.6f * sp;
    w += std::abs (keyFifths_) * 1.0f * sp + (keyFifths_ != 0 ? 0.6f * sp : 0.0f);
    if (first) w += 2.6f * sp;
    return w + 0.8f * sp;
}

float Engraver::barMinWidth (const Bar& bar, std::vector<std::pair<int, float>>& slotWidths) const
{
    const float sp = spec.staffSpace;
    slotWidths.clear();
    if (bar.multiRest > 1) { slotWidths.push_back ({ 0, 10.0f * sp }); return 12.0f * sp; }
    bool allBarRests = true;
    for (int s = 0; s < staffCount; ++s) for (auto& e : bar.staff[s]) if (! e.barRest) allBarRests = false;
    if (allBarRests) { slotWidths.push_back ({ 0, 6.0f * sp }); return 7.0f * sp; }

    struct Slot { int shortest = 0; float extra = 0, lyric = 0; };
    std::map<int, Slot> slots;
    for (int s = 0; s < staffCount; ++s)
        for (auto& e : bar.staff[s])
        {
            if (e.barRest) continue;
            auto& sl = slots[e.tick];
            if (sl.shortest == 0 || e.dur < sl.shortest) sl.shortest = e.dur;
            float extra = 0;
            int nAcc = 0;
            for (auto& h : e.heads)
            {
                if (h.showAccidental) ++nAcc;
                if (h.lyric.isNotEmpty()) sl.lyric = std::max (sl.lyric, (float) h.lyric.length() * 0.95f + 1.4f);
            }
            if (nAcc > 0) extra += 1.3f + (nAcc > 1 ? 1.0f : 0.0f);
            if (e.dotted) extra += 0.6f;
            for (size_t k = 1; k < e.heads.size(); ++k) if (e.heads[k].step - e.heads[k - 1].step == 1) { extra += 1.0f; break; }
            if (bar.twoVoices[s]) extra += 0.6f;
            sl.extra = std::max (sl.extra, extra);
        }
    float total = 1.2f * sp;
    for (auto& [tick, sl] : slots)
    {
        float w = 1.6f + 2.4f * std::sqrt (sl.shortest / (float) Q) + sl.extra;
        w = std::max (w, sl.lyric);
        slotWidths.push_back ({ tick, w * sp });
        total += w * sp;
    }
    return total + 0.6f * sp;
}

void Engraver::layout (const PageSpec& ps)
{
    if (! merged) mergeRests();
    spec = ps;
    systems.clear();
    pageSystems.clear();
    const float sp = spec.staffSpace;
    const float contentW = spec.width - 2 * spec.margin;

    std::vector<std::vector<std::pair<int, float>>> slotW (bars.size());
    std::vector<float> minW (bars.size());
    for (size_t i = 0; i < bars.size(); ++i) minW[i] = barMinWidth (bars[i], slotW[i]);

    size_t i = 0;
    bool first = true;
    while (i < bars.size())
    {
        System sys;
        sys.first = first;
        sys.headerWidth = headerWidthFor (first);
        const float avail = contentW - sys.headerWidth;
        float used = 0;
        size_t j = i;
        while (j < bars.size() && (j == i || used + minW[j] <= avail)) used += minW[j++];
        const bool last = j >= bars.size();
        const float scale = (last && used < avail * 0.65f) ? std::min (1.6f, avail / std::max (1.0f, used)) : avail / std::max (1.0f, used);
        float x = spec.margin + sys.headerWidth;
        for (size_t k = i; k < j; ++k)
        {
            PlacedBar pb;
            pb.bar = (int) k;
            pb.x = x;
            pb.width = minW[k] * scale;
            float sx = x + 1.2f * sp * scale;
            for (auto& [tick, w] : slotW[k])
            {
                float acc = 0;
                for (int s = 0; s < staffCount; ++s)
                    for (auto& e : bars[k].staff[s])
                        if (e.tick == tick && ! e.barRest)
                            for (auto& h : e.heads) if (h.showAccidental) acc = 1.3f * sp;
                // a long lyric is centred under its note: keep the head in the middle of the room it needs
                pb.slots.push_back ({ tick, sx + acc });
                sx += w * scale;
            }
            x += pb.width;
            sys.bars.push_back (pb);
        }
        systems.push_back (sys);
        i = j;
        first = false;
    }

    const float sysH = systemHeight() + belowRoom();
    const float gapBetween = 8.5f * sp;
    const float headerH = spec.title.isNotEmpty() ? 16.0f * sp : 4.0f * sp;
    const float footerH = spec.footer ? 4.0f * sp : 0.0f;
    float y = spec.margin + headerH + 5.0f * sp;
    pageSystems.push_back ({});
    for (size_t s = 0; s < systems.size(); ++s)
    {
        if (spec.height > 0 && ! pageSystems.back().empty() && y + aboveRoom() + sysH + 3.0f * sp > spec.height - spec.margin - footerH)
        {
            pageSystems.push_back ({});
            y = spec.margin + 4.0f * sp;
        }
        systems[s].y = y + aboveRoom();
        pageSystems.back().push_back ((int) s);
        y += aboveRoom() + sysH + gapBetween;
    }
    endlessHeight = y + spec.margin;
}

float Engraver::pageHeight (int) const { return spec.height > 0 ? spec.height : endlessHeight; }

void Engraver::drawPage (Canvas& c, int page, juce::Colour ink, const std::set<int>& selected, juce::Colour highlight) const
{
    hits.clear();
    if (page < 0 || page >= (int) pageSystems.size()) return;
    const float sp = spec.staffSpace;
    c.setColour (ink);

    if (page == 0)
    {
        float y = spec.margin + 3.2f * sp;
        if (spec.title.isNotEmpty())
        {
            c.text (spec.title, spec.width / 2, y + 2.6f * sp, 3.6f * sp, true, false, true, 0);
            y += 4.6f * sp;
            if (spec.subtitle.isNotEmpty()) c.text (spec.subtitle, spec.width / 2, y + 1.4f * sp, 1.9f * sp, false, true, true, 0);
            y += 4.0f * sp;
        }
        c.text (partLabel(), spec.margin, y + 1.0f * sp, 1.9f * sp, true, false, true, -1);
        const float tx = spec.margin + ((float) partLabel().length() * 1.05f + 3.0f) * sp;
        const float ty = y + 0.75f * sp;
        c.fillPath (noteHead (tx, ty, sp * 0.8f, 8, false));
        c.line (tx + headW * sp * 0.8f - 0.08f * sp, ty, tx + headW * sp * 0.8f - 0.08f * sp, ty - 2.6f * sp, 0.12f * sp);
        c.text ("= " + juce::String (juce::roundToInt (bpm)), tx + 1.5f * sp, ty + 0.45f * sp, 1.7f * sp, true, false, true, -1);
        if (swing_) c.text ("Swing", tx + 7.0f * sp, ty + 0.45f * sp, 1.8f * sp, true, true, true, -1);
        if (spec.height > 0) c.text (juce::String (bpb) + "/4 time", spec.width - spec.margin, y + 1.0f * sp, 1.5f * sp, false, true, true, 1);
    }

    for (int s : pageSystems[(size_t) page]) drawSystem (c, systems[(size_t) s], ink, selected, highlight);

    if (spec.footer && spec.height > 0)
    {
        const float fy = spec.height - spec.margin * 0.6f;
        if (page > 0) c.text (partLabel() + "  -  " + spec.title, spec.margin, fy, 1.4f * sp, false, true, true, -1);
        c.text (juce::String (page + 1) + " / " + juce::String (numPages()), spec.width - spec.margin, fy, 1.4f * sp, false, false, true, 1);
    }
}

void Engraver::drawSystem (Canvas& c, const System& sys, juce::Colour ink, const std::set<int>& selected, juce::Colour highlight) const
{
    const float sp = spec.staffSpace;
    const float x0 = spec.margin + (staffCount == 2 ? 1.6f * sp : 0.0f);
    const float x1 = sys.bars.empty() ? spec.width - spec.margin : sys.bars.back().x + sys.bars.back().width;
    const float lineW = 0.11f * sp;

    float staffTop[2] = { sys.y, sys.y + 4.0f * sp + staffGap() };
    for (int s = 0; s < staffCount; ++s)
        for (int l = 0; l < 5; ++l)
            c.line (x0, staffTop[s] + l * sp, x1, staffTop[s] + l * sp, lineW);

    const float bottomY = staffTop[staffCount - 1] + 4.0f * sp;
    c.line (x0, sys.y, x0, bottomY, 0.16f * sp);
    if (staffCount == 2)
    {
        const float bx = x0 - 0.5f * sp, top = sys.y, bot = bottomY, mid = (top + bot) / 2;
        juce::Path br;
        br.startNewSubPath (bx, top);
        br.cubicTo (bx - 1.4f * sp, top + (mid - top) * 0.3f, bx + 0.4f * sp, mid - (mid - top) * 0.25f, bx - 1.1f * sp, mid);
        br.cubicTo (bx + 0.4f * sp, mid + (bot - mid) * 0.25f, bx - 1.4f * sp, bot - (bot - mid) * 0.3f, bx, bot);
        br.cubicTo (bx - 1.0f * sp, bot - (bot - mid) * 0.3f, bx + 0.7f * sp, mid + (bot - mid) * 0.25f, bx - 0.8f * sp, mid);
        br.cubicTo (bx + 0.7f * sp, mid - (mid - top) * 0.25f, bx - 1.0f * sp, top + (mid - top) * 0.3f, bx, top);
        br.closeSubPath();
        c.fillPath (br);
    }

    for (int s = 0; s < staffCount; ++s)
    {
        const int cl = staffClef (s);
        const float top = staffTop[s];
        float x = x0 + 0.5f * sp;
        if (cl == 2) c.fillPath (bassClef (x, top + 1.0f * sp, sp));
        else if (cl == 5) c.fillPath (percClef (x, top + 2.0f * sp, sp));
        else
        {
            c.fillPath (trebleClef (x, top + 3.0f * sp, sp));
            if (opt.clef == 4) c.text ("8", x + 1.0f * sp, top + 7.6f * sp, 1.3f * sp, false, true, true, 0);
        }
        x = x0 + 4.6f * sp;
        if (keyFifths_ != 0)
        {
            static const int sharpSteps[7] = { 8, 5, 9, 6, 3, 7, 4 };
            static const int flatSteps[7]  = { 4, 7, 3, 6, 2, 5, 1 };
            const int shift = cl == 2 ? -2 : 0;
            for (int k = 0; k < std::abs (keyFifths_); ++k)
            {
                const int st = (keyFifths_ > 0 ? sharpSteps[k] : flatSteps[k]) + shift;
                c.fillPath (accidental (keyFifths_ > 0 ? 1 : -1, x, top + 4.0f * sp - st * sp / 2, sp));
                x += 1.0f * sp;
            }
            x += 0.6f * sp;
        }
        if (sys.first)
        {
            c.text (juce::String (bpb), x + 0.9f * sp, top + 1.85f * sp, 2.9f * sp, true, false, true, 0);
            c.text ("4", x + 0.9f * sp, top + 3.85f * sp, 2.9f * sp, true, false, true, 0);
        }
    }
    if (! sys.first && ! sys.bars.empty())
        c.text (juce::String (bars[(size_t) sys.bars.front().bar].index + 1), x0, sys.y - 1.2f * sp, 1.3f * sp, false, true, true, -1);

    // lyrics and dynamics go below the lowest note of the top staff in this line
    {
        int lowStep = bottomStep (0);
        for (auto& pb : sys.bars)
            for (auto& e : bars[(size_t) pb.bar].staff[0])
                if (! e.rest && ! e.heads.empty()) lowStep = std::min (lowStep, e.heads.front().step - (e.stemUp ? 0 : 7));
        const float lowY = staffTop[0] + 4.0f * sp - (lowStep - bottomStep (0)) * sp / 2;
        sysLyricY = 0; sysDynamicY = 0;
        sysLyricY = std::max (staffTop[0] + 7.4f * sp, lowY + 2.8f * sp);
        sysDynamicY = (staffCount == 1 && hasLyrics) ? sysLyricY + 3.2f * sp : std::max (staffTop[0] + 7.6f * sp, lowY + 3.0f * sp);
        if (staffCount == 2)
        {
            // between the two staves of a piano part
            sysDynamicY = std::min (sysDynamicY, staffTop[1] - (hasLyrics ? 0.6f : 1.6f) * sp);
            sysLyricY = std::min (sysLyricY, staffTop[1] - 3.6f * sp);
        }
    }

    // chord symbols sit above the highest note of the line
    {
        int highStep = bottomStep (0) + 8;
        for (auto& pb : sys.bars)
            for (auto& e : bars[(size_t) pb.bar].staff[0])
                if (! e.rest && ! e.heads.empty()) highStep = std::max (highStep, e.heads.back().step + (e.stemUp ? 7 : 0));
        const float highY = staffTop[0] + 4.0f * sp - (highStep - bottomStep (0)) * sp / 2;
        sys.chordY = std::min (sys.y - 1.6f * sp, highY - 1.8f * sp);
    }
    const size_t hitsStart = hits.size();

    std::vector<std::pair<juce::Point<float>, int>> openTies[2];
    for (auto& pb : sys.bars)
    {
        const auto& bar = bars[(size_t) pb.bar];
        for (auto& [tick, text] : bar.chords)
            c.text (text, xForTick (pb, tick) - 0.2f * sp, sys.chordY, 2.1f * sp, true, false, true, -1);
        for (int s = 0; s < staffCount; ++s)
        {
            if (bar.multiRest > 1)
            {
                const float my = staffTop[s] + 2.0f * sp;
                c.fillRect ({ pb.x + 1.5f * sp, my - 0.45f * sp, pb.width - 3.0f * sp, 0.9f * sp });
                c.line (pb.x + 1.5f * sp, my - 1.0f * sp, pb.x + 1.5f * sp, my + 1.0f * sp, 0.15f * sp);
                c.line (pb.x + pb.width - 1.5f * sp, my - 1.0f * sp, pb.x + pb.width - 1.5f * sp, my + 1.0f * sp, 0.15f * sp);
                c.text (juce::String (bar.multiRest), pb.x + pb.width / 2, staffTop[s] - 0.8f * sp, 2.4f * sp, true, false, true, 0);
                continue;
            }
            drawStaffEvents (c, bar, s, pb, staffTop[s], sp, ink, openTies[s], selected, highlight);
        }

        // dynamics under the (top) staff
        if (bar.multiRest <= 1 && (bar.dynamic.isNotEmpty() || bar.hairpin != 0))
        {
            const float dy = dynamicY (0, staffTop[0]);
            float dx = pb.x + 0.8f * sp;
            for (auto& sl : pb.slots) if (sl.tick <= bar.dynamicTick) dx = sl.x - 0.3f * sp;
            float hairStart = dx;
            if (bar.dynamic.isNotEmpty())
            {
                c.text (bar.dynamic, dx, dy, 2.3f * sp, true, true, true, -1);
                hairStart = dx + (float) bar.dynamic.length() * 1.3f * sp + 0.8f * sp;
            }
            if (bar.hairpin != 0)
            {
                const float hx1 = std::max (hairStart, pb.x + 1.0f * sp), hx2 = pb.x + pb.width - 1.0f * sp;
                const float my = dy - 0.7f * sp, open = 0.7f * sp;
                if (hx2 > hx1 + 2.0f * sp)
                {
                    if (bar.hairpin > 0) { c.line (hx1, my, hx2, my - open, 0.12f * sp); c.line (hx1, my, hx2, my + open, 0.12f * sp); }
                    else                 { c.line (hx1, my - open, hx2, my, 0.12f * sp); c.line (hx1, my + open, hx2, my, 0.12f * sp); }
                }
            }
        }

        const float bx = pb.x + pb.width;
        if (pb.bar == (int) bars.size() - 1)
        {
            c.line (bx - 0.75f * sp, sys.y, bx - 0.75f * sp, bottomY, 0.16f * sp);
            c.fillRect ({ bx - 0.5f * sp, sys.y, 0.5f * sp, bottomY - sys.y });
        }
        else c.line (bx, sys.y, bx, bottomY, 0.16f * sp);
    }
    for (int s = 0; s < staffCount; ++s)
        for (auto& [pt, dir] : openTies[s])
            c.fillPath (tie (pt.x, x1 + 0.5f * sp, pt.y, dir > 0, sp));

    // slurs over legato phrases (a phrase running on from / into another line is cut at the edge)
    const float musicStart = sys.bars.empty() ? x0 : sys.bars.front().x;
    for (auto& members : slurs)
    {
        std::vector<const HitHead*> here;
        for (int m : members)
            for (size_t h = hitsStart; h < hits.size(); ++h)
                if (hits[h].note == m) { here.push_back (&hits[h]); break; }
        if (here.empty()) continue;
        int down = 0;
        for (auto* h : here) if (! h->stemUp) ++down;
        const bool above = down * 2 >= (int) here.size();   // the slur goes on the side away from the stems
        const bool startsHere = here.front()->note == members.front(), endsHere = here.back()->note == members.back();
        float xa = startsHere ? here.front()->box.getCentreX() : musicStart;
        float xb = endsHere ? here.back()->box.getCentreX() : x1;
        if (xb - xa < 1.5f * sp) continue;
        const float off = (above ? -1.0f : 1.0f) * 1.1f * sp;
        float ya = here.front()->box.getCentreY() + off, yb = here.back()->box.getCentreY() + off;
        // clear every note under it
        float extreme = above ? std::min (ya, yb) : std::max (ya, yb);
        for (auto* h : here) extreme = above ? std::min (extreme, h->box.getCentreY() + off) : std::max (extreme, h->box.getCentreY() + off);
        const float bow = juce::jlimit (0.8f * sp, 2.6f * sp, (xb - xa) * 0.08f);
        const float cy = above ? extreme - bow : extreme + bow;
        const float th = 0.22f * sp * (above ? -1.0f : 1.0f);
        juce::Path p;
        p.startNewSubPath (xa, ya);
        p.cubicTo (xa + (xb - xa) * 0.2f, cy, xb - (xb - xa) * 0.2f, cy, xb, yb);
        p.cubicTo (xb - (xb - xa) * 0.2f, cy - th, xa + (xb - xa) * 0.2f, cy - th, xa, ya);
        p.closeSubPath();
        c.fillPath (p);
    }
}

void Engraver::drawStaffEvents (Canvas& c, const Bar& bar, int s, const PlacedBar& pb, float top, float sp, juce::Colour ink,
                                std::vector<std::pair<juce::Point<float>, int>>& openTies, const std::set<int>& selected, juce::Colour highlight) const
{
    const int bottom = bottomStep (s);
    const bool drums = staffClef (s) == 5;
    const bool two = bar.twoVoices[s];
    const float middleY = top + 2.0f * sp;
    auto yOf = [&] (int step) { return top + 4.0f * sp - (step - bottom) * sp / 2; };
    auto xOf = [&] (int tick)
    {
        for (auto& sl : pb.slots) if (sl.tick == tick) return sl.x;
        return pb.x + 1.0f * sp;
    };
    auto b32 = [] (int base) { return base / 3; };   // the glyph helpers count in 32nds

    const auto& events = bar.staff[s];

    // ---- stem directions; the lower voice steps aside where the two touch ----
    for (auto& e : events)
    {
        e.x = xOf (e.tick);
        e.beamed = false;
        if (e.rest || e.heads.empty()) continue;
        if (two && e.voice == 1)
            for (auto& o : events)
                if (o.voice == 0 && o.tick == e.tick && ! o.rest && ! o.heads.empty()
                    && std::abs (o.heads.front().step - e.heads.back().step) <= 1) e.x += headW * sp;
        double mean = 0;
        for (auto& h : e.heads) mean += h.step;
        mean /= (double) e.heads.size();
        e.stemUp = two ? e.voice == 0 : (drums ? true : mean < bottom + 4);
        const float topHead = yOf (e.heads.back().step), botHead = yOf (e.heads.front().step);
        e.stemEndY = e.stemUp ? std::min (topHead - 3.5f * sp, two ? topHead - 3.5f * sp : middleY)
                              : std::max (botHead + 3.5f * sp, two ? botHead + 3.5f * sp : middleY);
    }

    // ---- beams: eighths and shorter, one group per beat and voice ----
    std::vector<std::vector<const Event*>> groups;
    for (int v = 0; v < 2; ++v)
    {
        std::vector<const Event*> cur;
        int curBeat = -1;
        for (auto& e : events)
        {
            if (e.voice != v) continue;
            const bool beamable = ! e.rest && e.base <= 12 && ! e.heads.empty();
            const int beat = e.tick / Q;
            if (! beamable || beat != curBeat)
            {
                if (cur.size() >= 2) groups.push_back (cur);
                cur.clear();
            }
            if (beamable) { cur.push_back (&e); curBeat = beat; }
            else curBeat = -1;
        }
        if (cur.size() >= 2) groups.push_back (cur);
    }
    for (auto& gp : groups)
    {
        double mean = 0; int n = 0;
        for (auto* e : gp) for (auto& h : e->heads) { mean += h.step; ++n; }
        const bool up = two ? gp.front()->voice == 0 : (drums ? true : mean / n < bottom + 4);
        auto stemX = [&] (const Event* e) { return up ? e->x + headW * sp - 0.06f * sp : e->x + 0.06f * sp; };
        auto naturalEnd = [&] (const Event* e) { return up ? yOf (e->heads.back().step) - 3.5f * sp : yOf (e->heads.front().step) + 3.5f * sp; };
        float y1 = naturalEnd (gp.front()), y2 = naturalEnd (gp.back());
        y2 = juce::jlimit (y1 - sp, y1 + sp, y2);
        const float xa = stemX (gp.front()), xb = stemX (gp.back());
        auto beamYRaw = [&] (float x) { return xb > xa ? y1 + (y2 - y1) * (x - xa) / (xb - xa) : y1; };
        float shift = 0;
        for (auto* e : gp)
        {
            const float head = up ? yOf (e->heads.back().step) : yOf (e->heads.front().step);
            const float by = beamYRaw (stemX (e));
            if (up) shift = std::min (shift, (head - 2.8f * sp) - by);
            else    shift = std::max (shift, (head + 2.8f * sp) - by);
        }
        y1 += shift; y2 += shift;
        auto beamY = [&] (float x) { return xb > xa ? y1 + (y2 - y1) * (x - xa) / (xb - xa) : y1; };
        for (auto* e : gp) { e->stemUp = up; e->beamed = true; e->stemEndY = beamY (stemX (e)); }
        const float thick = 0.48f * sp, dir = up ? 1.0f : -1.0f;
        auto beam = [&] (float xs, float xe, int level)
        {
            const float off = dir * level * 0.75f * sp;
            juce::Path p;
            p.startNewSubPath (xs, beamY (xs) + off);
            p.lineTo (xe, beamY (xe) + off);
            p.lineTo (xe, beamY (xe) + off + dir * thick);
            p.lineTo (xs, beamY (xs) + off + dir * thick);
            p.closeSubPath();
            c.fillPath (p);
        };
        beam (xa - 0.06f * sp, xb + 0.06f * sp, 0);
        for (int level = 1; level <= 2; ++level)
        {
            const int need = level == 1 ? 6 : 3;
            for (size_t k = 0; k < gp.size(); ++k)
            {
                if (gp[k]->base > need) continue;
                const bool prev = k > 0 && gp[k - 1]->base <= need;
                const bool next = k + 1 < gp.size() && gp[k + 1]->base <= need;
                if (next) beam (stemX (gp[k]), stemX (gp[k + 1]), level);
                else if (! prev)
                {
                    const float sx = stemX (gp[k]);
                    if (k + 1 < gp.size()) beam (sx, sx + 1.1f * sp, level);
                    else beam (sx - 1.1f * sp, sx, level);
                }
            }
        }
    }

    // ---- notes and rests ----
    std::vector<std::pair<float, juce::String>> lyrics;   // (centre x, syllable)
    for (auto& e : events)
    {
        if (e.barRest)
        {
            c.fillPath (restGlyph (32, pb.x + pb.width / 2 - 0.6f * sp, middleY, sp));
            continue;
        }
        if (e.rest)
        {
            const float ry = middleY + (two ? (e.voice == 0 ? -1.0f : 1.0f) * sp : 0.0f);
            c.fillPath (restGlyph (b32 (e.base), e.x, ry, sp));
            if (e.dotted) { juce::Path d; d.addEllipse (e.x + 1.6f * sp, ry - 0.75f * sp, 0.36f * sp, 0.36f * sp); c.fillPath (d); }
            continue;
        }

        std::vector<float> headX (e.heads.size(), e.x);
        if (e.stemUp)
        {
            for (size_t k = 1; k < e.heads.size(); ++k)
                if (e.heads[k].step - e.heads[k - 1].step == 1 && headX[k - 1] == e.x) headX[k] = e.x + headW * sp - 0.08f * sp;
        }
        else
        {
            for (size_t k = e.heads.size() - 1; k-- > 0;)
                if (e.heads[k + 1].step - e.heads[k].step == 1 && headX[k + 1] == e.x) headX[k] = e.x - headW * sp + 0.08f * sp;
        }
        int accColumn = 0, lastAccStep = -100;
        for (size_t k = e.heads.size(); k-- > 0;)
        {
            const auto& h = e.heads[k];
            const float y = yOf (h.step);
            const bool sel = selected.count (h.note) > 0;
            if (sel) c.setColour (highlight);
            c.fillPath (noteHead (headX[k], y, sp, b32 (e.base), h.cross));
            if (sel) c.setColour (ink);
            hits.push_back ({ juce::Rectangle<float> (headX[k] - 0.2f * sp, y - 0.7f * sp, (headW + 0.4f) * sp, 1.4f * sp), h.note, lyricY (s, top), e.stemUp, middleY });
            for (int st = bottom - 2; st >= h.step; st -= 2)
                c.line (headX[k] - 0.35f * sp, yOf (st), headX[k] + (headW + 0.35f) * sp, yOf (st), 0.14f * sp);
            for (int st = bottom + 10; st <= h.step; st += 2)
                c.line (headX[k] - 0.35f * sp, yOf (st), headX[k] + (headW + 0.35f) * sp, yOf (st), 0.14f * sp);
            if (h.showAccidental)
            {
                accColumn = (lastAccStep - h.step < 6) ? accColumn + 1 : 0;
                lastAccStep = h.step;
                const float ax = std::min (e.x, headX[k]) - (accidentalWidth (h.alter) + 0.25f) * sp - accColumn * 1.05f * sp;
                c.fillPath (accidental (h.alter, ax, y, sp));
            }
            if (e.dotted)
            {
                const bool onLine = ((h.step - bottom) % 2 + 2) % 2 == 0;
                const float dy = onLine ? (e.stemUp || ! two ? -0.5f : 0.5f) * sp : 0.0f;
                juce::Path d; d.addEllipse (e.x + (headW + (e.base >= 96 ? 0.6f : 0.35f)) * sp, y + dy - 0.18f * sp, 0.36f * sp, 0.36f * sp);
                c.fillPath (d);
            }
            if (h.tiedFromPrev)
            {
                bool found = false;
                for (auto it = openTies.begin(); it != openTies.end(); ++it)
                    if (std::abs (it->first.y - (y + (it->second > 0 ? 0.55f : -0.55f) * sp)) < 0.1f * sp)
                    {
                        c.fillPath (tie (it->first.x, headX[k] + 0.1f * sp, it->first.y, it->second > 0, sp));
                        openTies.erase (it);
                        found = true;
                        break;
                    }
                if (! found)
                    c.fillPath (tie (std::max (pb.x - 2.0f * sp, headX[k] - 3.0f * sp), headX[k] + 0.1f * sp, y + (e.stemUp ? 0.55f : -0.55f) * sp, e.stemUp, sp));
            }
            if (h.tieToNext)
                openTies.push_back ({ { headX[k] + (headW - 0.05f) * sp, y + (e.stemUp ? 0.55f : -0.55f) * sp }, e.stemUp ? 1 : -1 });
            if (h.lyric.isNotEmpty() && e.voice == 0) lyrics.push_back ({ e.x + headW * sp / 2, h.lyric });
        }

        // staccato dot and accent on the side away from the stem (outside the stems for two voices)
        {
            bool stacc = false, acc = false;
            for (auto& h : e.heads) if (! h.tiedFromPrev) { stacc = stacc || (h.marks & staccato); acc = acc || (h.marks & accent); }
            if (stacc || acc)
            {
                const bool markAbove = two ? e.voice == 0 : ! e.stemUp;
                const int edgeStep = markAbove ? e.heads.back().step : e.heads.front().step;
                float my = yOf (edgeStep) + (markAbove ? -1.1f : 1.1f) * sp;
                if (two) my = markAbove ? std::min (my, e.stemEndY - 0.9f * sp) : std::max (my, e.stemEndY + 0.9f * sp);
                // a dot inside the staff sits in a space, not on a line
                const float rel = (top + 4.0f * sp - my) / (sp / 2);
                const int stepPos = (int) std::lround (rel);
                if (stepPos >= 0 && stepPos <= 8 && stepPos % 2 == 0) my += (markAbove ? -0.5f : 0.5f) * sp;
                const float cx = e.x + headW * sp / 2;
                if (stacc)
                {
                    juce::Path d; d.addEllipse (cx - 0.2f * sp, my - 0.2f * sp, 0.4f * sp, 0.4f * sp);
                    c.fillPath (d);
                    my += (markAbove ? -1.0f : 1.0f) * sp;
                }
                if (acc)
                {
                    juce::Path a;
                    a.startNewSubPath (cx - 0.7f * sp, my - 0.42f * sp);
                    a.lineTo (cx + 0.7f * sp, my);
                    a.lineTo (cx - 0.7f * sp, my + 0.42f * sp);
                    juce::Path stroked;
                    juce::PathStrokeType (0.13f * sp).createStrokedPath (stroked, a);
                    c.fillPath (stroked);
                }
            }
        }

        if (e.base < 96)
        {
            const float sx = e.stemUp ? e.x + headW * sp - 0.06f * sp : e.x + 0.06f * sp;
            const float from = e.stemUp ? yOf (e.heads.front().step) : yOf (e.heads.back().step);
            c.line (sx, from, sx, e.stemEndY, 0.12f * sp);
            if (! e.beamed && e.base <= 12)
                c.fillPath (flagGlyph (sx, e.stemEndY, e.stemUp, e.base >= 12 ? 1 : e.base >= 6 ? 2 : 3, sp));
        }
    }

    // ---- triplet marks: a "3" over each triplet beat, with a bracket unless it's one beamed group ----
    for (int v = 0; v < 2; ++v)
        for (int beat = 0; beat < bpb; ++beat)
        {
            std::vector<const Event*> grp;
            for (auto& e : events) if (e.voice == v && e.tuplet && e.tick / Q == beat) grp.push_back (&e);
            if (grp.empty()) continue;
            // above the notes (below for a lower voice), clear of the lyrics underneath
            const bool up = ! two || v == 0;
            bool allBeamed = true;
            for (auto* e : grp) if (! e->beamed) allBeamed = false;
            const float xa = grp.front()->x, xb = grp.back()->x + headW * sp;
            float y = up ? top - 1.4f * sp : top + 5.4f * sp;
            for (auto* e : grp)
                if (! e->rest && ! e->heads.empty())
                {
                    const float headTop = top + 4.0f * sp - (e->heads.back().step - bottom) * sp / 2 - 1.2f * sp;
                    const float headBot = top + 4.0f * sp - (e->heads.front().step - bottom) * sp / 2 + 1.2f * sp;
                    if (up) y = std::min (y, std::min (headTop, e->stemUp ? e->stemEndY - 1.0f * sp : headTop));
                    else    y = std::max (y, std::max (headBot, ! e->stemUp ? e->stemEndY + 1.0f * sp : headBot));
                }
            // a beamed group shows just the number on its beam side; otherwise a bracket
            if (allBeamed && grp.front()->stemUp != up) allBeamed = false;
            const float mid = (xa + xb) / 2;
            if (! allBeamed)
            {
                const float hook = (up ? 0.6f : -0.6f) * sp;
                c.line (xa, y, mid - 0.9f * sp, y, 0.1f * sp);
                c.line (mid + 0.9f * sp, y, xb, y, 0.1f * sp);
                c.line (xa, y, xa, y + hook, 0.1f * sp);
                c.line (xb, y, xb, y + hook, 0.1f * sp);
            }
            c.text ("3", mid, y + 0.55f * sp, 1.6f * sp, true, true, true, 0);
        }

    // ---- lyrics, with a hyphen between the syllables of a word ----
    if (s == 0 && ! lyrics.empty())
    {
        std::sort (lyrics.begin(), lyrics.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        const float ly = lyricY (s, top);
        for (size_t i = 0; i < lyrics.size(); ++i)
        {
            auto text = lyrics[i].second;
            const bool hyphen = text.endsWithChar ('-');
            if (hyphen) text = text.dropLastCharacters (1);
            c.text (text, lyrics[i].first, ly, 1.75f * sp, false, false, true, 0);
            if (hyphen)
            {
                const float nx = i + 1 < lyrics.size() ? lyrics[i + 1].first : pb.x + pb.width;
                c.text ("-", (lyrics[i].first + nx) / 2, ly, 1.75f * sp, false, false, true, 0);
            }
        }
    }
}

bool Engraver::beatToPoint (double beat, juce::Point<float>& topLeft, float& height) const
{
    const int bt = barTicks();
    const double tick = beat * Q;
    for (auto& sys : systems)
        for (auto& pb : sys.bars)
        {
            const auto& bar = bars[(size_t) pb.bar];
            const int span = bar.multiRest > 1 ? bar.multiRest : 1;
            const double t0 = (double) bar.index * bt, t1 = t0 + span * bt;
            if (tick < t0 || tick >= t1) continue;
            float x;
            if (bar.multiRest > 1 || pb.slots.size() < 2)
                x = pb.x + (float) ((tick - t0) / (t1 - t0)) * pb.width;
            else
            {
                const double inBar = tick - t0;
                x = pb.x + pb.width;
                float prevX = pb.x; double prevT = 0;
                for (auto& sl : pb.slots)
                {
                    if (sl.tick > inBar) { x = prevX + (float) ((inBar - prevT) / std::max (1.0e-9, sl.tick - prevT)) * (sl.x - prevX); break; }
                    prevX = sl.x; prevT = sl.tick;
                }
                if (inBar >= pb.slots.back().tick)
                    x = pb.slots.back().x + (float) ((inBar - pb.slots.back().tick) / std::max (1.0, (double) bt - pb.slots.back().tick)) * (pb.x + pb.width - pb.slots.back().x);
            }
            topLeft = { x, sys.y - 2.0f * spec.staffSpace };
            height = systemHeight() + 4.0f * spec.staffSpace;
            return true;
        }
    return false;
}

double Engraver::pointToBeat (juce::Point<float> p) const
{
    const int bt = barTicks();
    for (auto& sys : systems)
    {
        if (p.y < sys.y - 4.0f * spec.staffSpace || p.y > sys.y + systemHeight() + belowRoom() + 2.0f * spec.staffSpace) continue;
        for (auto& pb : sys.bars)
        {
            if (p.x < pb.x || p.x >= pb.x + pb.width) continue;
            const auto& bar = bars[(size_t) pb.bar];
            const int span = bar.multiRest > 1 ? bar.multiRest : 1;
            double tick = (double) bar.index * bt;
            if (bar.multiRest > 1 || pb.slots.empty()) tick += (p.x - pb.x) / pb.width * span * bt;
            else
                for (auto& sl : pb.slots) if (sl.x - 0.5f * spec.staffSpace <= p.x) tick = (double) bar.index * bt + sl.tick;
            return tick / Q;
        }
    }
    return -1;
}

int Engraver::noteAt (juce::Point<float> p) const
{
    for (auto& h : hits) if (h.box.contains (p)) return h.note;
    return -1;
}

bool Engraver::notePosition (int note, juce::Rectangle<float>& head, float& lyricBaseline) const
{
    for (auto& h : hits) if (h.note == note) { head = h.box; lyricBaseline = h.lyricY; return true; }
    return false;
}

int Engraver::movePitchBySteps (int pitch, int steps) const
{
    if (clef_ == 5) return juce::jlimit (0, 127, pitch + steps);
    const int shift = opt.transpose + (opt.clef == 4 ? 12 : 0);
    int step = 0, alter = 0;
    spell (pitch + shift, step, alter);
    step += steps;
    const int letter = ((step % 7) + 7) % 7;
    const int octave = (int) std::floor (step / 7.0);
    return juce::jlimit (0, 127, (octave + 1) * 12 + naturalPc[letter] + keyAlter[letter] - shift);
}

bool Engraver::pointToNote (juce::Point<float> p, int& pitch, double& beat) const
{
    const float sp = spec.staffSpace;
    const int bt = barTicks();
    for (auto& sys : systems)
    {
        float staffTop[2] = { sys.y, sys.y + 4.0f * sp + staffGap() };
        if (p.y < sys.y - 6.0f * sp || p.y > staffTop[staffCount - 1] + 10.0f * sp) continue;
        int s = 0;
        if (staffCount == 2 && std::abs (p.y - (staffTop[1] + 2.0f * sp)) < std::abs (p.y - (staffTop[0] + 2.0f * sp))) s = 1;
        for (auto& pb : sys.bars)
        {
            if (p.x < pb.x || p.x >= pb.x + pb.width) continue;
            const auto& bar = bars[(size_t) pb.bar];
            if (bar.multiRest > 1) return false;
            // the beat: a note's slot if the click is on it, else the rhythm grid between the slots
            double tick;
            const float startX = pb.x + 1.0f * sp, endX = pb.x + pb.width - 0.5f * sp;
            std::vector<std::pair<float, double>> anchors { { startX, 0.0 } };
            for (auto& sl : pb.slots) if (sl.x > startX) anchors.push_back ({ sl.x, (double) sl.tick });
            anchors.push_back ({ endX, (double) bt });
            tick = 0;
            for (size_t i = 0; i + 1 < anchors.size(); ++i)
                if (p.x >= anchors[i].first - 0.6f * sp && p.x < anchors[i + 1].first - 0.6f * sp)
                {
                    const double f = juce::jlimit (0.0, 1.0, (double) ((p.x - anchors[i].first) / std::max (1.0f, anchors[i + 1].first - anchors[i].first)));
                    tick = anchors[i].second + f * (anchors[i + 1].second - anchors[i].second);
                    if (std::abs (p.x - anchors[i].first) < 0.8f * sp) tick = anchors[i].second;
                }
            const int g = juce::jmax (3, opt.grid * 3);
            tick = std::floor (tick / g + 0.5) * g;
            beat = ((double) bar.index * bt + std::min (tick, (double) bt - g)) / Q;

            const int bottom = bottomStep (s);
            const float bottomY = staffTop[s] + 4.0f * sp;
            const int step = bottom + (int) std::lround ((bottomY - p.y) / (sp / 2));
            if (clef_ == 5) { pitch = drumPitchForStep (step); return true; }
            const int letter = ((step % 7) + 7) % 7;
            const int octave = (int) std::floor (step / 7.0);
            const int written = (octave + 1) * 12 + naturalPc[letter] + keyAlter[letter];
            pitch = juce::jlimit (0, 127, written - opt.transpose - (opt.clef == 4 ? 12 : 0));
            return true;
        }
    }
    return false;
}

} // namespace rs::score
