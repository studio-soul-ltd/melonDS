/*
    Duotone: Test battles, the developers' sprite checklist (GPL-3.0, same as melonDS). TestBattles.h.
*/
#include "TestBattles.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>

#include <QFontMetrics>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>

#include "BattlePanel.h"
#include "DsRam.h"
#include "GameData.h"
#include "IronDebug.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "RoundMenu.h"
#include "TouchControls.h"

using namespace melonDS;
using PanelStyle::PhoneCard;

namespace
{
// the DS buttons (active high, as the shell's pad mask)
const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
const u32 BtnR = 1 << 8, BtnL = 1 << 9, BtnY = 1 << 11;
}

void TestBattles::load(const std::string& romDir)
{
    testFile = romDir + "/test_battles.txt";
    loadTestMons();
}

void TestBattles::startFromList(u16 packed, bool mine)
{
    if (mine) testMineReq = packed;
    else if (wild) wild(packed, false);
    testFighting = testLastSpecies = packed & 0x7FF;
    testFightingForm = testLastForm = packed >> 11;
    testLastMine = testFightingMine = mine;
    testSeenBattle = testWon = false;
    testTurbo = true;
    testTurboFrames = 0;
}

const char* const TestBattles::TestProblemNames[TestProblems] =
    {"Jitter", "Gaps", "Stray px", "Boxes", "Morph", "Colours", "Cut off", "Other"};
const char* const TestBattles::TestProblemWords[TestProblems] =
    {"jitter", "gaps", "stray-pixels", "black-boxes", "morphs", "colours", "cut-off", "other"};
// Each problem is kept per side: bits 0-7 the front, 8-15 the back ("back-<word>" in the file).
// Older files: their ticks were made on fronts (front words), and "back-wrong" (the old catch-all
// "Back" chip) is now the back's "other".


void TestBattles::loadTestMons()
{
    // one line per Pokemon / form: "<species>[/<form>] [front-done] [back-done] [problem words...]";
    // older files have "battled" / "beaten" (taken as the Fight test, the front) and the oldest list
    // only the beaten species
    struct Saved { bool front = false, back = false; u32 probs = 0; };
    std::map<std::string, Saved> saved;
    if (FILE* f = fopen(testFile.c_str(), "r"))
    {
        char line[512];
        while (fgets(line, sizeof line, f))
        {
            std::istringstream in(line);
            std::string key;
            if (!(in >> key) || !std::isdigit((unsigned char)key[0])) continue;
            if (key.find('/') == std::string::npos) key += "/0";
            Saved sv;
            sv.front = true;   // (the oldest files: the species alone)
            std::string w;
            bool any = false;
            u32& probs = sv.probs;
            while (in >> w)
            {
                if (!any) { sv.front = false; any = true; }
                if (w == "battled" || w == "beaten" || w == "front-done") sv.front = true;
                if (w == "back-done") sv.back = true;
                for (int k = 0; k < TestProblems; k++)
                {
                    if (w == TestProblemWords[k]) probs |= 1u << k;
                    if (w == std::string("back-") + TestProblemWords[k]) probs |= 1u << (TestProblems + k);
                }
                if (w == "back-wrong") probs |= 1u << (TestProblems + 7);
            }
            saved[key] = sv;
        }
        fclose(f);
    }
    testMons.clear();
    testScroll = 0;
    testShownCursor = -1;
    testPress = TestPress();
    // still pictures with idle motion (P lines: species, form, side; the game data reader): 1 front, 2 back, 3 both
    std::map<std::pair<int, int>, int> stills;
    const std::vector<int32_t> pictures = GameData::List(DUO_LIST_TEST_PICTURES);
    for (size_t i = 0; i + 1 < pictures.size(); i += 2)
    {
        const QString side = GameData::Text(DUO_TEXT_TEST_PICTURE_SIDE, int(i / 2));
        stills[{pictures[i], pictures[i + 1]}] = side == "both" ? 3 : side == "back" ? 2 : 1;
    }
    auto add = [&](TestMon m) {
        auto it = saved.find(std::to_string(m.species) + "/" + std::to_string(m.form));
        if (it != saved.end())
        {
            m.front = it->second.front;
            m.back = it->second.back;
            m.done = m.front && m.back;
            m.problems = it->second.probs;
        }
        m.still = stills.count({m.species, m.form}) ? stills[{m.species, m.form}] : 0;
        testMons.push_back(m);
    };
    // every Pokemon from #650 to the last (GameData::SpeciesCount, the H line): all have sprites
    // of ours since White 2 Upgrade went (C5), and the phone has no src/narc to look in
    for (int sp = 650; sp <= GameData::SpeciesCount(); sp++)
    {
        TestMon m;
        m.species = sp;
        add(m);
    }
    // the forms with sprites of ours (F lines: species, form, label; the game data reader)
    const std::vector<int32_t> forms = GameData::List(DUO_LIST_TEST_FORMS);
    for (size_t i = 0; i + 1 < forms.size(); i += 2)
    {
        TestMon f;
        f.species = forms[i];
        f.form = forms[i + 1];
        f.label = GameData::Text(DUO_TEXT_TEST_FORM, int(i / 2)).toStdString();
        add(f);
    }
    sortTestMons();
}

// not battled yet first (in number order), battled ones at the bottom
void TestBattles::sortTestMons()
{
    std::stable_sort(testMons.begin(), testMons.end(), [](const TestMon& a, const TestMon& b) {
        if (a.done != b.done) return !a.done;
        return std::make_pair(a.species, a.form) < std::make_pair(b.species, b.form);
    });
}

void TestBattles::saveTestMons()
{
    if (FILE* f = fopen(testFile.c_str(), "w"))
    {
        for (const TestMon& m : testMons)
        {
            if (!m.front && !m.back && !m.problems) continue;
            fprintf(f, "%d/%d", m.species, m.form);
            if (m.front) fprintf(f, " front-done");
            if (m.back) fprintf(f, " back-done");
            if (!m.front && !m.back) fprintf(f, " not-battled");
            for (int k = 0; k < 2 * TestProblems; k++)
                if (m.problems & (1u << k)) fprintf(f, " %s%s", k < TestProblems ? "" : "back-", TestProblemWords[k % TestProblems]);
            fprintf(f, "\n");
        }
        fclose(f);
    }
}

void TestBattles::startTestBattle(int i, bool mine)
{
    if (i < 0 || i >= int(testMons.size())) return;
    // the game's mailbox takes species | form << 11 (as the encounter tables pack them)
    u16 packed = u16(testMons[i].species | testMons[i].form << 11);
    testLastSpecies = testMons[i].species;   // for "Again"
    testLastForm = testMons[i].form;
    testLastMine = mine;
    testFightingMine = mine;
    if (mine) testMineReq = packed;   // sent from frame() once our real lead is copied
    else if (wild) wild(packed, false);
    testTurbo = true;                 // straight into the battle's menu
    testTurboFrames = 0;
    testFighting = testMons[i].species;
    testFightingForm = testMons[i].form;
    testSeenBattle = testWon = false;
    testOpen = false;
    if (started) started();   // (the shell's round-button menu closes too)
}

// The list, in two views switched by the tabs at the top (or L / R):
//   Battle    a row per Pokemon / form: its Fight button (with the STILL tag, the tick and a red
//             count of the problems ticked), then As mine (it as our lead: its back sprite);
//   Problems  its name, then a chip per problem (tap to tick / untick).
// Problems can also be ticked during the battle, in the panel at the top left (paintTestQuick).
// The list scrolls by dragging (a flick keeps it rolling, slowing down: testFling) or the wheel;
// the D-pad's row is kept in view. On a phone (or with IRON_PHONE_LAYOUT on a PC) it fills the
// window less the camera cutout (the on-screen controls are hidden meanwhile: hidesControls),
// with bigger text and, in the Problems view, each row's chips on a second line.
void TestBattles::paintTestBattles(QPainter& p, int winW, int winH)
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    const bool phone = true;
#else
    // (IRON_PHONE_LAYOUT set: the phone layout on a PC, for checking it with panel_shot)
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
#endif
    stepTestFling();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    QRect area = TouchControls::FullArea(winW, winH).toRect();
    QRect card = phone ? PhoneCard(area) : QRect(winW * 0.04, winH * 0.06, winW * 0.92, winH * 0.88);
    PanelStyle::DuoCard(p, card, winH * 0.03);
    // (upright, a phone held in portrait: smaller, by the width, and a two-line header)
    const bool upright = phone && area.height() > area.width();
    int unit = phone ? std::max(12, upright ? area.width() / 21 : area.height() / 15) : winH / 24;
    QFont font = p.font();
    int n = int(testMons.size());
    int done = 0, stills = 0;
    for (const TestMon& m : testMons) { done += m.done; stills += m.still != 0; }
    const bool problemsView = testView == 1;

    // header: title, the two views' tabs, Close
    QRect head(card.x() + unit * 0.6, card.y() + unit * 0.35, card.width() - unit * 1.2, unit * 1.5);
    testClose = QRect(head.right() - unit * 4.6, head.y(), unit * 4.6, head.height());
    PanelStyle::GameButton(p, testClose, QColor(96, 104, 128), head.height() * 0.3);
    PanelStyle::SetGameFont(font, std::max(10, int(head.height() * 0.5)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, testClose, Qt::AlignCenter, "Close");
    if (testCursor == n)
    {
        QPainterPath hl;
        hl.addRoundedRect(testClose.adjusted(-4, -4, 4, 4), head.height() * 0.3 + 4, head.height() * 0.3 + 4);
        p.setPen(QPen(PanelStyle::Duo::Pink, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    }
    int tabW = int(unit * (phone ? 5.2 : 5.6));
    for (int t = 0; t < 2; t++)
    {
        testTabs[t] = upright ? QRect(head.x() + t * (tabW + unit / 4), head.bottom() + unit / 3, tabW, head.height())
                              : QRect(testClose.x() - unit / 2 - (2 - t) * (tabW + unit / 4), head.y(), tabW, head.height());
        bool on = testView == t;
        PanelStyle::GameButton(p, testTabs[t], on ? QColor(72, 136, 232) : QColor(66, 72, 96), head.height() * 0.3);
        PanelStyle::OutlinedText(p, testTabs[t], Qt::AlignCenter, t == 0 ? "Battle" : "Problems",
                                 on ? Qt::white : QColor(180, 184, 200));
    }
    // Again: the last test once more (Fight or As mine, as it was), e.g. to tick a problem forgotten
    testAgain = QRect();
    int titleRight = upright ? testClose.x() - unit / 2 : testTabs[0].x() - unit / 2;
    int lastIndex = -1;
    for (int k = 0; k < n; k++)
        if (testMons[k].species == testLastSpecies && testMons[k].form == testLastForm) { lastIndex = k; break; }
    if (lastIndex >= 0)
    {
        const TestMon& lm = testMons[lastIndex];
        QString lname = !lm.label.empty() ? QString::fromStdString(lm.label)
                        : GameData::SpeciesNamed(lm.species);
        QString label = QString("↻ Again: %1%2").arg(lname).arg(testLastMine ? " (mine)" : "");
        PanelStyle::SetGameFont(font, std::max(9, int(head.height() * 0.42)));
        p.setFont(font);
        int w = std::min(QFontMetrics(font).horizontalAdvance(label) + int(unit * 1.2),
                         upright ? head.right() - testTabs[1].right() - unit / 2 : int(card.width() * (phone ? 0.34 : 0.3)));
        testAgain = upright ? QRect(head.right() - w, testTabs[1].y(), w, head.height()) : QRect(titleRight - w, head.y(), w, head.height());
        PanelStyle::GameButton(p, testAgain, QColor(200, 120, 40), head.height() * 0.3);
        PanelStyle::OutlinedText(p, testAgain.adjusted(unit / 3, 0, -unit / 3, 0), Qt::AlignCenter,
                                 QFontMetrics(font).elidedText(label, Qt::ElideRight, w - unit));
        if (!upright) titleRight = testAgain.x() - unit / 2;
    }
    PanelStyle::SetGameFont(font, std::max(10, int(unit * (phone ? 0.8 : 1.0))));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(head.x(), head.y(), titleRight - head.x(), head.height()),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             phone ? QString("TESTS  %1 / %2").arg(done).arg(n)
                                   : QString("TEST BATTLES  %1 / %2  ·  %3 still").arg(done).arg(n).arg(stills));

    // the list
    int footerH = phone ? 0 : int(unit * 1.4);
    // the slider on the right (a track you can grab anywhere), the rows left of it
    const int barW = int(unit * (phone ? 1.6 : 1.1));
    const int headBottom = upright ? testTabs[0].bottom() : head.bottom();
    testBody = QRect(card.x() + unit * 0.6, headBottom + unit * 0.5, card.width() - unit * 1.2 - barW - unit / 3, 0);
    testBody.setBottom(card.bottom() - unit * 0.4 - footerH);
    testBar = QRect(testBody.right() + unit / 3, testBody.y(), barW, testBody.height());
    const int gap = std::max(4, unit / 4);
    const int rh = phone ? int(unit * 1.5) : std::min(int(unit * 2.0), testBody.height() / 10 - unit / 4);   // a button
    const bool twoLines = phone && problemsView;              // the chips under the name
    const int chipH = phone ? int(unit * 1.15) : int(rh * 0.84);
    // Problems: a line of chips for the front and one for the back (under the name on a phone)
    const int rowH = !problemsView ? rh : twoLines ? rh + 2 * (gap + chipH) : 2 * chipH + gap;
    testPitch = rowH + (problemsView ? unit * 0.6 : unit / 4);
    testMaxScroll = std::max<qreal>(0, n * testPitch - (testBody.height() + (testPitch - rowH)));
    if (testCursor != testShownCursor && testCursor < n && !testPress.on)   // the D-pad: keep its row in view
    {
        qreal top = testCursor * testPitch;
        if (top < testScroll) testScroll = top;
        if (top + rowH > testScroll + testBody.height()) testScroll = top + rowH - testBody.height();
        testFlingV = 0;
    }
    testShownCursor = testCursor;
    testScroll = std::clamp<qreal>(testScroll, 0, testMaxScroll);

    p.save();
    p.setClipRect(testBody);
    testDrawn.clear();
    auto highlight = [&](const QRect& box, qreal radius) {
        QPainterPath hl;
        hl.addRoundedRect(box.adjusted(-3, -3, 3, 3), radius + 3, radius + 3);
        p.setPen(QPen(PanelStyle::Duo::Pink, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    };
    auto pill = [&](int right, int cy, const QString& text, const QColor& fill, const QColor& edge) {
        QFont tf = font;
        PanelStyle::SetGameFont(tf, std::max(9, int(rh * (phone ? 0.36 : 0.32))));
        p.setFont(tf);
        QFontMetrics tm(tf);
        int w = tm.horizontalAdvance(text) + rh / 2, h = int(rh * 0.56);
        QRect r(right - w, cy - h / 2, w, h);
        QPainterPath pp;
        pp.addRoundedRect(r, h / 2.0, h / 2.0);
        p.fillPath(pp, fill);
        p.setPen(QPen(edge, 2));
        p.drawPath(pp);
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, text, Qt::white);
        p.setFont(font);
        return r.x();
    };
    int firstRow = std::max(0, int(testScroll / testPitch));
    for (int i = firstRow; i < n; i++)
    {
        int y = testBody.y() + int(std::round(i * testPitch - testScroll));
        if (y > testBody.bottom()) break;
        const TestMon& m = testMons[i];
        TestRowRects rr;
        rr.index = i;
        bool cur = i == testCursor;
        QString name = !m.label.empty() ? QString::fromStdString(m.label)
                       : GameData::SpeciesNamed(m.species);
        int problems = __builtin_popcount(m.problems);
        if (!problemsView)
        {
            // one button (press: the test it still needs; hold: fight again; both done: choose)
            rr.mine = QRect();
            rr.name = QRect(testBody.x(), y, testBody.width(), rh);
            // green: both tests done; cyan: one of them; blue: neither
            const QColor half(36, 128, 140);
            PanelStyle::GameButton(p, rr.name, m.done ? QColor(52, 120, 84) : (m.front || m.back) ? half : QColor(72, 96, 152), rh * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(rh * (phone ? 0.5 : 0.42))));
            p.setFont(font);
            QRect in = rr.name.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, QString("#%1  %2").arg(m.species).arg(name));
            QFontMetrics fm(font);
            // the two tests, ticked when done (the next one in yellow)
            QString mineT = m.back ? QString("✓ As mine") : QString("As mine");
            QString fightT = m.front ? QString("✓ Fight") : QString("Fight");
            int mw = fm.horizontalAdvance(mineT), fw = fm.horizontalAdvance(fightT), sp = int(rh * 0.5);
            PanelStyle::OutlinedText(p, QRect(in.right() - mw, in.y(), mw, in.height()), Qt::AlignRight | Qt::AlignVCenter, mineT,
                                     m.back ? QColor(160, 240, 170) : m.front ? QColor(255, 224, 120) : QColor(200, 190, 230));
            PanelStyle::OutlinedText(p, QRect(in.right() - mw - sp - fw, in.y(), fw, in.height()), Qt::AlignRight | Qt::AlignVCenter, fightT,
                                     m.front ? QColor(160, 240, 170) : QColor(255, 224, 120));
            int tw = mw + sp + fw;
            int right = in.right() - tw - rh / 3;
            if (m.still)
                right = pill(right, rr.name.center().y(), m.still == 3 ? "STILL" : m.still == 1 ? "STILL FRONT" : "STILL BACK",
                             QColor(214, 132, 40), QColor(255, 214, 150)) - rh / 4;
            if (problems)
                pill(right, rr.name.center().y(), QString("%1 problem%2").arg(problems).arg(problems == 1 ? "" : "s"),
                     QColor(176, 52, 52), QColor(255, 170, 170));
            PanelStyle::SetGameFont(font, std::max(9, int(rh * (phone ? 0.46 : 0.4))));
            p.setFont(font);
            if (cur) highlight(rr.name, rh * 0.3);
        }
        else
        {
            // the name (Fight), then a chip per problem: red when ticked
            int nameW = twoLines ? testBody.width() : std::max(int(testBody.width() * 0.26), int(unit * 8));
            rr.name = QRect(testBody.x(), y, nameW, twoLines ? rh : rowH);
            PanelStyle::GameButton(p, rr.name, m.done ? QColor(52, 120, 84) : (m.front || m.back) ? QColor(36, 128, 140) : QColor(72, 96, 152), rh * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(rh * (phone ? 0.5 : 0.42))));
            p.setFont(font);
            QRect in = rr.name.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, QString("#%1  %2").arg(m.species).arg(name));
            if (m.still && twoLines)
                pill(in.right(), rr.name.center().y(), m.still == 3 ? "STILL" : m.still == 1 ? "STILL FRONT" : "STILL BACK",
                     QColor(214, 132, 40), QColor(255, 214, 150));
            if (cur && testCol == 0) highlight(rr.name, rh * 0.3);
            // "Front" / "Back" labels, then each side's chips
            int labelW = int(unit * (phone ? 2.6 : 2.4));
            int chipsX = (twoLines ? testBody.x() : rr.name.right() + gap * 2) + labelW;
            double chipW = double(testBody.right() - chipsX - gap * (TestProblems - 1)) / TestProblems;
            for (int side = 0; side < 2; side++)
            {
                int chipsY = twoLines ? y + rh + gap + side * (chipH + gap) : y + side * (chipH + gap);
                PanelStyle::SetGameFont(font, std::max(9, int(chipH * 0.46)));
                p.setFont(font);
                PanelStyle::OutlinedText(p, QRect(chipsX - labelW, chipsY, labelW - gap, chipH), Qt::AlignRight | Qt::AlignVCenter,
                                         side ? "Back" : "Front", side ? QColor(220, 190, 255) : QColor(190, 220, 255));
                PanelStyle::SetGameFont(font, phone ? std::max(9, std::min(16, int(chipW / 5.6)))
                                                    : std::max(8, int(std::min(chipH * 0.42, chipW / 5.2))));
                p.setFont(font);
                for (int k = 0; k < TestProblems; k++)
                {
                    int bit = side * TestProblems + k;
                    QRect ch(chipsX + int(k * (chipW + gap)), chipsY, int(chipW), chipH);
                    rr.chips[bit] = ch;
                    bool on = m.problems & (1u << bit);
                    PanelStyle::GameButton(p, ch, on ? QColor(176, 52, 52) : QColor(58, 62, 84), chipH * 0.25);
                    PanelStyle::OutlinedText(p, ch, Qt::AlignCenter, QString(on ? "\u2717 " : "") + TestProblemNames[k],
                                             on ? QColor(255, 255, 255) : QColor(170, 174, 192));
                    if (cur && testCol == bit + 1) highlight(ch, chipH * 0.25);
                }
            }
        }
        testDrawn.push_back(rr);
    }
    p.restore();
    // the slider: a track, and a thumb as long as the share of the list shown (at least 2 units)
    if (testMaxScroll > 0)
    {
        qreal total = n * testPitch;
        testThumbH = std::max<qreal>(unit * 2.2, testBar.height() * testBar.height() / total);
        qreal thumbY = testBar.y() + (testBar.height() - testThumbH) * testScroll / testMaxScroll;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 40));
        p.drawRoundedRect(testBar, testBar.width() / 2.0, testBar.width() / 2.0);
        QRectF thumb(testBar.x() + 2, thumbY, testBar.width() - 4, testThumbH);
        p.setBrush(testPress.bar ? QColor(255, 224, 64, 230) : QColor(230, 234, 246, 210));
        p.drawRoundedRect(thumb, thumb.width() / 2, thumb.width() / 2);
        p.setPen(QPen(QColor(60, 64, 84), 2));   // grip lines
        for (int k = -1; k <= 1; k++)
        {
            qreal gy = thumb.center().y() + k * unit * 0.22;
            p.drawLine(QPointF(thumb.x() + thumb.width() * 0.3, gy), QPointF(thumb.right() - thumb.width() * 0.3, gy));
        }
    }
    else testBar = QRect();
    if (!phone)
    {
        PanelStyle::SetGameFont(font, std::max(9, int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.3, card.width(), unit), Qt::AlignCenter,
                                 n ? (problemsView ? "Up/Down or drag: Pokemon    Left/Right: Fight / problems    A or tap: fight or tick    L/R: Battle view    B: close"
                                                   : "Up/Down or drag: Pokemon    A or tap: the next test    Y or hold: fight again    L/R: Problems view    B: close")
                                   : "No converted Pokemon yet",
                                 QColor(220, 220, 230));
    }
    // "which test?" (both done): Fight / As mine over the list
    testChooseFight = testChooseMine = testChooseBox = QRect();
    if (testChoose >= 0 && testChoose < int(testMons.size()))
    {
        const int bw = int(unit * (phone ? 6.5 : 6.0)), bh = int(unit * (phone ? 2.4 : 2.0)), pad = int(unit * 0.8);
        testChooseBox = QRect(0, 0, bw * 2 + pad * 3, bh + pad * 3 + int(unit * 1.4));
        testChooseBox.moveCenter(testBody.center());
        p.setPen(QPen(QColor(255, 255, 255, 220), std::max(2, int(unit * 0.12))));
        p.setBrush(QColor(20, 26, 40, 240));
        p.drawRoundedRect(testChooseBox, unit * 0.6, unit * 0.6);
        PanelStyle::SetGameFont(font, std::max(10, int(unit * 0.7)));
        p.setFont(font);
        const TestMon& m = testMons[testChoose];
        QString name = !m.label.empty() ? QString::fromStdString(m.label) : GameData::SpeciesNamed(m.species);
        PanelStyle::OutlinedText(p, QRect(testChooseBox.x(), testChooseBox.y() + pad / 2, testChooseBox.width(), int(unit * 1.4)),
                                 Qt::AlignCenter, "Test " + name + " again:");
        testChooseFight = QRect(testChooseBox.x() + pad, testChooseBox.bottom() - pad - bh, bw, bh);
        testChooseMine = QRect(testChooseFight.right() + pad, testChooseFight.y(), bw, bh);
        PanelStyle::GameButton(p, testChooseFight, QColor(72, 96, 152), bh * 0.3);
        PanelStyle::GameButton(p, testChooseMine, QColor(120, 84, 160), bh * 0.3);
        PanelStyle::OutlinedText(p, testChooseFight, Qt::AlignCenter, "Fight");
        PanelStyle::OutlinedText(p, testChooseMine, Qt::AlignCenter, "As mine");
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(2, int(unit * 0.15))));
        p.drawRoundedRect(testChooseSel ? testChooseMine : testChooseFight, bh * 0.3, bh * 0.3);
    }
    p.restore();
}

// a row's button: the test it still needs (Fight, then As mine); a hold fights again; with both
// done the chooser asks which
void TestBattles::testAct(int index, bool held)
{
    if (index < 0 || index >= int(testMons.size())) return;
    const TestMon& m = testMons[index];
    if (held) startTestBattle(index, false);
    else if (!m.front) startTestBattle(index, false);
    else if (!m.back) startTestBattle(index, true);
    else { testChoose = index; testChooseSel = 0; }
    ver++;
}

// the list opened (again): read afresh (ticks, problems), but where it was left: scroll, view and
// cursor kept (the Pokemon just battled has moved to the bottom)
void TestBattles::reopen()
{
#ifdef IRON_RELEASE
    // the player build has no test battles: the list never opens (its callers stay the same in
    // both builds)
#else
    qreal scroll = testScroll;
    int cursor = testCursor;
    loadTestMons();
    testScroll = scroll;
    testCursor = std::clamp(cursor, 0, std::max(0, int(testMons.size()) - 1));
    testShownCursor = testCursor;   // (no jump: the scroll stays as it was)
    testOpen = true;
    ver++;
#endif
}

// the slider: the thumb's centre goes to the finger (top of the track = the list's start, bottom
// = its end)
void TestBattles::testScrollToBar(int y)
{
    qreal span = testBar.height() - testThumbH;
    if (span <= 0 || testMaxScroll <= 0) return;
    qreal f = std::clamp<qreal>((y - testBar.y() - testThumbH / 2) / span, 0, 1);
    testScroll = f * testMaxScroll;
    testFlingV = 0;
    ver++;
}

// a flick keeps the list rolling: its speed falls off over about a second (friction), it stops
// at the ends, at a touch, or when slow
void TestBattles::stepTestFling()
{
    if (testFlingV == 0) return;
    auto now = std::chrono::steady_clock::now();
    qreal dt = std::min<qreal>(0.05, std::chrono::duration<qreal>(now - testFlingAt).count());
    testFlingAt = now;
    testScroll += testFlingV * dt;
    testFlingV *= std::exp(-2.6 * dt);
    if (testScroll <= 0 || testScroll >= testMaxScroll || std::abs(testFlingV) < 30) testFlingV = 0;
    testScroll = std::clamp<qreal>(testScroll, 0, testMaxScroll);
}

// a tap on the list (lifted without dragging): the tabs, Close, Fight, As mine, a problem chip
void TestBattles::testTap(int x, int y, bool held)
{
    if (testChoose >= 0)
    {
        const int i = testChoose;
        testChoose = -1;
        if (testChooseFight.contains(x, y)) startTestBattle(i, false);
        else if (testChooseMine.contains(x, y)) startTestBattle(i, true);
        ver++;
        return;   // (a tap elsewhere just closes it)
    }
    if (testClose.contains(x, y)) { testOpen = false; ver++; return; }
    if (testAgain.contains(x, y))
    {
        for (int k = 0; k < int(testMons.size()); k++)
            if (testMons[k].species == testLastSpecies && testMons[k].form == testLastForm)
            {
                startTestBattle(k, testLastMine);
                break;
            }
        ver++;
        return;
    }
    for (int t = 0; t < 2; t++)
        if (testTabs[t].contains(x, y)) { testView = t; testCol = 0; ver++; return; }
    if (!testBody.contains(x, y)) return;
    for (const TestRowRects& rr : testDrawn)
    {
        if (rr.index < 0 || rr.index >= int(testMons.size())) continue;
        if (rr.name.contains(x, y))
        {
            if (testView == 0) testAct(rr.index, held);
            else startTestBattle(rr.index);
            ver++;
            return;
        }
        for (int k = 0; k < 2 * TestProblems; k++)
            if (rr.chips[k].contains(x, y))
            {
                testCursor = testShownCursor = rr.index;   // (no jump: it's on the screen)
                testCol = k + 1;
                testMons[rr.index].problems ^= 1u << k;
                saveTestMons();
                ver++;
                return;
            }
    }
}

// In a test battle: a small panel at the top left with the tested Pokemon's problem chips (tap to
// tick / untick, saved at once) and End test, so problems are noted while watching the sprite.
void TestBattles::paintQuick(QPainter& p, const QRectF& safe, bool inBattle, bool subMenu, qreal panelTop)
{
    for (QRect& r : testQuickChips) r = QRect();
    testQuickEnd = QRect();
    if (!inBattle || !testFighting || testEnding || subMenu) return;
    if (safe.height() > safe.width() && panelTop > 0) { paintTestNotch(p, safe, panelTop); return; }   // upright
    TestMon* m = nullptr;
    for (TestMon& t : testMons)
        if (t.species == testFighting && t.form == testFightingForm) { m = &t; break; }
    if (!m) return;
    // upright (portrait): a wide 4 x 2 grid under the DS's view (it would cover our own Pokemon
    // at the top left), in the extra world shown below it; else the top left, 2 x 4
    const bool upright = safe.height() > safe.width();
    const qreal u = std::max<qreal>(9, (upright ? safe.width() * 1.6 : safe.height()) / 34);   // a chip's text height
    const int cols = upright ? 4 : 2, rows = TestProblems / cols, gap = std::max(3, int(u / 3));
    const int cw = upright ? int((safe.width() - u * 2.2 - (cols - 1) * gap) / cols) : int(u * 5.4), ch = int(u * 2.0);
    // (sideways: under the round button, which is top left in battle)
    const int below = upright ? 0 : std::max(24, int(safe.height() * 0.085 * 0.75)) + int(safe.height() * 0.03);
    QRect box(int(safe.x() + u * 0.6), int(safe.y() + u * 0.6) + below, cols * cw + (cols - 1) * gap + int(u),
              int(u * 1.9) + (rows + 1) * (ch + gap) + int(u * 0.5));
    testDrawerKnob = QRect();
    if (upright)
    {
        // a drawer that slides down from the top edge: closed, only its knob (top left) shows;
        // a tap on the knob opens / closes it (eased, ~0.22 s)
        qreal t = std::clamp<qreal>(testDrawerClock.isValid() ? testDrawerClock.elapsed() / 220.0 : 1.0, 0, 1);
        qreal e = 1 - (1 - t) * (1 - t) * (1 - t);
        qreal open = testDrawerOpen ? e : 1 - e;
        testDrawerMoving = t < 1;
        box.moveTop(int(safe.y() - box.height() * (1 - open)));
        int kw = int(u * 7.5), kh = int(u * 2.2);
        testDrawerKnob = QRect(box.x(), box.bottom() + 1, kw, kh);
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath bp;
    bp.addRoundedRect(box, u * 0.6, u * 0.6);
    p.fillPath(bp, QColor(14, 16, 28, 190));
    p.setPen(QPen(QColor(255, 255, 255, 160), 2));
    p.drawPath(bp);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(9, int(u * 0.95)));
    p.setFont(font);
    QString name = !m->label.empty() ? QString::fromStdString(m->label)
                   : GameData::SpeciesNamed(m->species);
    // the side on the screen: the foe's front (Fight), or our back (As mine)
    const int side = testFightingMine ? 1 : 0;
    PanelStyle::OutlinedText(p, QRect(box.x() + u * 0.5, box.y() + u * 0.3, box.width() - u, u * 1.4),
                             Qt::AlignLeft | Qt::AlignVCenter, name + (side ? "  \u00B7 back" : "  \u00B7 front"));
    PanelStyle::SetGameFont(font, std::max(8, int(u * 0.85)));
    p.setFont(font);
    int x0 = box.x() + int(u * 0.5), y0 = box.y() + int(u * 1.9);
    for (int k = 0; k < TestProblems; k++)
    {
        QRect r(x0 + (k % cols) * (cw + gap), y0 + (k / cols) * (ch + gap), cw, ch);
        testQuickChips[k] = r;
        bool on = m->problems & (1u << (side * TestProblems + k));
        PanelStyle::GameButton(p, r, on ? QColor(176, 52, 52) : QColor(58, 62, 84), ch * 0.3);
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, QString(on ? "✗ " : "") + TestProblemNames[k],
                                 on ? Qt::white : QColor(190, 194, 210));
    }
    testQuickEnd = QRect(x0, y0 + rows * (ch + gap), cols * cw + (cols - 1) * gap, ch);
    PanelStyle::GameButton(p, testQuickEnd, QColor(150, 110, 60), ch * 0.3);
    PanelStyle::OutlinedText(p, testQuickEnd, Qt::AlignCenter, "End test (B)");
    if (!testDrawerKnob.isNull())
    {
        // the drawer's knob: a tab under its left end
        QPainterPath kp;
        kp.addRoundedRect(testDrawerKnob, testDrawerKnob.height() * 0.45, testDrawerKnob.height() * 0.45);
        p.fillPath(kp, QColor(14, 16, 28, 220));
        p.setPen(QPen(QColor(64, 200, 255), 2));
        p.drawPath(kp);
        int probs = __builtin_popcount(m->problems >> (side * TestProblems) & 0xFFu);
        PanelStyle::OutlinedText(p, testDrawerKnob, Qt::AlignCenter,
                                 QString(testDrawerOpen ? "\u25B2 Problems" : "\u25BC Problems") + (probs ? QString(" (%1)").arg(probs) : QString()),
                                 QColor(200, 236, 255));
        if (!testDrawerOpen && !testDrawerMoving)   // closed: nothing else of it is on the screen
        {
            for (QRect& r : testQuickChips) r = QRect();
            testQuickEnd = QRect();
        }
    }
    p.restore();
}


// Upright test battles: a notch on the battle panel's top edge, at its right end. A tap slides the
// problems panel up from behind the battle panel; its End test button then sits where the notch
// was (notch, then End test: the same spot), and the notch rides on the panel's top edge (a tap
// there closes it). The chips tick the side on the screen (front for Fight, back for As mine).
void TestBattles::paintTestNotch(QPainter& p, const QRectF& full, qreal panelTop)
{
    TestMon* m = nullptr;
    for (TestMon& t : testMons)
        if (t.species == testFighting && t.form == testFightingForm) { m = &t; break; }
    if (!m) return;
    const int side = testFightingMine ? 1 : 0;
    const QColor cyan(64, 200, 255);
    const qreal W = full.width(), u = W / 100.0, Y0 = panelTop;
    qreal t = std::clamp<qreal>(testDrawerClock.isValid() ? testDrawerClock.elapsed() / 220.0 : 1.0, 0, 1);
    qreal e = 1 - (1 - t) * (1 - t) * (1 - t);
    const qreal open = testDrawerOpen ? e : 1 - e;
    testDrawerMoving = t < 1;
    const qreal chipH = 8 * u, gap = 1.6 * u, notchW = 28 * u, notchH = 6.5 * u;
    const qreal panelH = 2 * u + 5 * u + 3 * (chipH + gap) + 2 * u;
    const QRectF panel(full.x() + 2 * u, Y0 - panelH * open, W - 4 * u, panelH + 4 * u);
    QFont font = p.font();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (open > 0.001)
    {
        p.save();
        p.setClipRect(QRectF(full.x(), full.y(), W, Y0 - full.y()));   // it comes out from behind the battle panel
        QPainterPath pp;
        pp.addRoundedRect(panel, 3 * u, 3 * u);
        QLinearGradient g(panel.topLeft(), panel.bottomLeft());
        g.setColorAt(0, QColor(40, 43, 50));
        g.setColorAt(0.15, QColor(20, 22, 27));
        g.setColorAt(1, QColor(10, 11, 14));
        p.fillPath(pp, g);
        p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
        p.drawPath(pp);
        p.setPen(QPen(cyan, std::max<qreal>(1.2, u * 0.3), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(panel.left() + 4 * u, panel.top() + 1.2 * u), QPointF(panel.right() - notchW - 4 * u, panel.top() + 1.2 * u));
        QString name = !m->label.empty() ? QString::fromStdString(m->label)
                       : GameData::SpeciesNamed(m->species);
        PanelStyle::SetGameFont(font, std::max(9, int(4 * u)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRectF(panel.left() + 3 * u, panel.top() + 2.2 * u, panel.width() - notchW - 6 * u, 5 * u).toRect(),
                                 Qt::AlignLeft | Qt::AlignVCenter, name + (side ? "  \u00B7 back" : "  \u00B7 front"), QColor(200, 236, 255));
        const int cols = 4;
        const qreal cw = (panel.width() - 6 * u - (cols - 1) * gap) / cols;
        const qreal y0 = panel.top() + 7.5 * u;
        PanelStyle::SetGameFont(font, std::max(8, int(3.4 * u)));
        p.setFont(font);
        const bool live = testDrawerOpen && open > 0.98;   // taps only once it's out
        for (int k = 0; k < TestProblems; k++)
        {
            QRectF r(panel.left() + 3 * u + (k % cols) * (cw + gap), y0 + (k / cols) * (chipH + gap), cw, chipH);
            if (live) testQuickChips[k] = r.toRect();
            bool on = m->problems & (1u << (side * TestProblems + k));
            PanelStyle::GameButton(p, r.toRect(), on ? QColor(176, 52, 52) : QColor(58, 62, 84), chipH * 0.3);
            PanelStyle::OutlinedText(p, r.toRect(), Qt::AlignCenter, QString(on ? "\u2717 " : "") + TestProblemNames[k],
                                     on ? Qt::white : QColor(190, 194, 210));
        }
        // End test at the bottom right: where the notch is when it's closed
        QRectF end(full.right() - 2 * u - notchW, y0 + 2 * (chipH + gap), notchW, chipH);
        if (live) testQuickEnd = end.toRect();
        PanelStyle::GameButton(p, end.toRect(), QColor(150, 110, 60), chipH * 0.3);
        PanelStyle::OutlinedText(p, end.toRect(), Qt::AlignCenter, "End test");
        p.restore();
    }
    // the notch: a tab on top of the battle panel's edge (closed) or of the problems panel's (open)
    const qreal notchY = (open > 0.001 ? panel.top() : Y0) - notchH + 0.5 * u;
    QRectF notch(full.right() - 2 * u - notchW, notchY, notchW, notchH);
    QPainterPath np;
    np.addRoundedRect(notch.adjusted(0, 0, 0, 2 * u), 2.4 * u, 2.4 * u);
    p.save();
    p.setClipRect(QRectF(notch.left() - 2, notch.top() - 2, notch.width() + 4, notch.height() + 2));   // (only the top corners rounded)
    QLinearGradient ng(notch.topLeft(), notch.bottomLeft());
    ng.setColorAt(0, QColor(52, 56, 64));
    ng.setColorAt(1, QColor(22, 24, 29));
    p.fillPath(np, ng);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
    p.drawPath(np);
    p.restore();
    // its chevron (up: opens, down: closes) and how many problems are ticked on this side
    QPainterPath chev;
    qreal cx = notch.center().x(), cy = notch.center().y() + 0.3 * u, aw = 2.2 * u, ah = 1.1 * u * (testDrawerOpen ? -1 : 1);
    chev.moveTo(cx - aw, cy + ah);
    chev.lineTo(cx, cy - ah);
    chev.lineTo(cx + aw, cy + ah);
    p.setPen(QPen(cyan, std::max<qreal>(2, u * 0.8), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(chev);
    int probs = __builtin_popcount(m->problems >> (side * TestProblems) & 0xFFu);
    if (probs)
    {
        QRectF badge(notch.right() - 6 * u, notch.top() + 1 * u, 4.4 * u, 4.4 * u);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(200, 52, 52));
        p.drawEllipse(badge);
        PanelStyle::SetGameFont(font, std::max(8, int(3 * u)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, badge.toRect(), Qt::AlignCenter, QString::number(probs));
    }
    testDrawerKnob = notch.toRect();
    p.restore();
}

// --- the frame (emulator thread) -----------------------------------------------------------------

void TestBattles::frame(const AppFrame& f)
{
    NDS* nds = f.nds;
    const u32 was = ver;
    // fast test battles: full speed until the battle's menu is ready (or 60 s of game time)
    if (testTurbo && (++testTurboFrames > 3600 || (f.game.inBattle && battle.actionMenuUp())))
    {
        testTurbo = false;
        ver++;
    }
    // "End test battle" (the shell presses through it meanwhile): over once back on the map
    if (testEnding && !f.game.inBattle && f.game.field) { testEnding = false; ver++; }
    // after a test battle, back on the map: the list opens again where it was
    if (testReopenIn > 0 && f.game.field && !f.game.inBattle && --testReopenIn == 0 && !testOpen && !round.isOpen() && !f.game.training)
        reopen();
    // "As mine": copy our real lead (the first party copy in RAM), then ask for the battle; after
    // it, once on the map for 30 frames (the game has written the battle's party back over ours
    // by then), put the lead back into every party copy
    if (testMineReq && f.game.field && !f.game.inBattle)
    {
        auto parties = GameData::FindParties(nds);
        // (offsets into main RAM: u32 capacity, u32 count, then the 220-byte Pokemon)
        if (!parties.empty() && nds->MainRAM[parties[0] + 4] > 0)
        {
            std::memcpy(testLead, nds->MainRAM + parties[0] + 8, sizeof testLead);
            // which copies are ours afterwards: the same count and the same Pokemon after the lead
            testPartyCount = nds->MainRAM[parties[0] + 4];
            for (u32 k = 1; k < 6; k++) testPartyPids[k] = k < testPartyCount ? Rd32(nds, 0x2000000 + parties[0] + 8 + k * 220) : 0;
            testLeadSaved = true;
            if (wild) wild(testMineReq, true);
        }
        else IronDebug::Event(f.instance, "panel", "test battle as ours: party not found");
        testMineReq = 0;
    }
    if (testLeadRestoreIn > 0 && f.game.field && !f.game.inBattle && --testLeadRestoreIn == 0 && testLeadSaved)
    {
        int n = 0;
        for (u32 p : GameData::FindParties(nds))
        {
            // only copies of our party (other parties in RAM, such as a battle's leftovers, are left alone)
            bool ours = nds->MainRAM[p + 4] == testPartyCount;
            for (u32 k = 1; k < testPartyCount && ours; k++) ours = Rd32(nds, 0x2000000 + p + 8 + k * 220) == testPartyPids[k];
            if (!ours) continue;
            std::memcpy(nds->MainRAM + p + 8, testLead, sizeof testLead);
            n++;
        }
        testLeadSaved = false;
        IronDebug::Event(f.instance, "panel", "test battle as ours: lead put back (%d party copies)", n);
    }
    // a test battle: ticked off when its Pokemon faints, once the battle is over
    if (testFighting)
    {
        if (f.game.inBattle)
        {
            testSeenBattle = true;
            if (battle.foeFainted(testFighting)) testWon = true;
        }
        else if (testSeenBattle)
        {
            // battled (won or not): that side's test is done (Fight = front, As mine = back); with
            // both done it's ticked off and goes to the bottom of the list
            for (TestMon& m : testMons)
                if (m.species == testFighting && m.form == testFightingForm)
                {
                    (testFightingMine ? m.back : m.front) = true;
                    m.done = m.front && m.back;
                }
            sortTestMons();
            saveTestMons();
            IronDebug::Event(f.instance, "panel", "test battle over: species %d form %d %s",
                             testFighting, testFightingForm, testWon ? "beaten" : "not beaten");
            testFighting = 0;
            testSeenBattle = testWon = false;
            if (testLeadSaved) testLeadRestoreIn = 30;   // our real lead goes back (see above)
            testReopenIn = 20;   // and the list comes back, where it was left
            ver++;
        }
    }
    if (ver != was) host.redraw();
}

bool TestBattles::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (!testOpen) return false;
    const u32 was = ver, pressedNow = b.pressed;
    int n = int(testMons.size());   // rows, then Close (n)
    if (pressedNow & Up) testCursor = (testCursor + n) % (n + 1);
    if (pressedNow & Down) testCursor = (testCursor + 1) % (n + 1);
    if (testChoose >= 0)   // the "which test?" chooser takes the buttons
    {
        if (pressedNow & (Left | Right)) testChooseSel ^= 1;
        if (pressedNow & BtnA) { const int i = testChoose; testChoose = -1; startTestBattle(i, testChooseSel == 1); }
        if (pressedNow & BtnB) testChoose = -1;
        if (pressedNow) ver++;
        if (ver != was) host.redraw();
        return true;
    }
    if (pressedNow & (BtnL | BtnR)) { testView ^= 1; testCol = 0; }   // Battle <-> Problems
    const int cols = testView == 0 ? 1 : 2 * TestProblems + 1;   // the button | Fight, front chips, back chips
    if (pressedNow & Left) testCol = (testCol + cols - 1) % cols;
    if (pressedNow & Right) testCol = (testCol + 1) % cols;
    if (testCol >= cols) testCol = 0;
    if (pressedNow & BtnA)
    {
        if (testCursor >= n) testOpen = false;
        else if (testView == 0) testAct(testCursor, false);
        else if (testCol == 0) startTestBattle(testCursor);
        else { testMons[testCursor].problems ^= 1u << (testCol - 1); saveTestMons(); }
    }
    if ((pressedNow & BtnY) && testView == 0 && testCursor < n) testAct(testCursor, true);   // Y: fight again
    if (pressedNow & BtnB) testOpen = false;
    if (pressedNow) ver++;
    if (ver != was) host.redraw();
    return true;   // the game gets no buttons meanwhile
}

// --- touches (GUI thread) ------------------------------------------------------------------------

bool TestBattles::press(QPoint at)
{
    const int x = at.x(), y = at.y();
    // decided when lifted (release): a tap acts, a drag scrolls the list
    testPress = TestPress();
    testPress.on = true;
    testPress.at = std::chrono::steady_clock::now();
    testPress.start = QPoint(x, y);
    testPress.startScroll = testScroll;
    testPress.stoppedFling = testFlingV != 0;   // a touch stops a roll (and isn't a tap)
    testFlingV = 0;
    testPress.samples.clear();
    testPress.samples.push_back({std::chrono::steady_clock::now(), qreal(y)});
    if (testBar.adjusted(-testBar.width() / 2, 0, testBar.width(), 0).contains(x, y))   // (a generous target)
    {
        testPress.bar = true;   // the slider: the list follows the finger along the track
        testScrollToBar(y);
    }
    return true;   // it takes every touch while open
}

void TestBattles::drag(QPoint at)
{
    if (!testOpen || !testPress.on) return;
    const u32 was = ver;
    const int y = at.y();
    if (testPress.bar) { testScrollToBar(y); if (ver != was) host.redraw(); return; }
    int dy = y - testPress.start.y();
    if (!testPress.dragged && std::abs(dy) < std::max<qreal>(10, testPitch * 0.2)) return;   // (nothing changed)
    testPress.dragged = true;
    qreal s = std::clamp<qreal>(testPress.startScroll - dy, 0, testMaxScroll);
    if (s != testScroll) { testScroll = s; ver++; }
    auto now = std::chrono::steady_clock::now();
    testPress.samples.push_back({now, qreal(y)});
    while (testPress.samples.size() > 2 && now - testPress.samples.front().first > std::chrono::milliseconds(120))
        testPress.samples.erase(testPress.samples.begin());
    if (ver != was) host.redraw();
}

void TestBattles::release(QPoint at, bool)
{
    if (!testPress.on) return;
    const int x = at.x(), y = at.y();   // ((-1, -1): lost)
    bool tap = testOpen && !testPress.dragged && !testPress.stoppedFling && !testPress.bar && x >= 0 && y >= 0;   // (x < 0: lost)
    if (testPress.bar) { testPress = TestPress(); ver++; host.redraw(); return; }
    if (testOpen && testPress.dragged && testPress.samples.size() >= 2)
    {
        // a flick: keep rolling at the finger's speed over its last ~0.1 s
        auto& a = testPress.samples.front();
        auto& b = testPress.samples.back();
        qreal dt = std::chrono::duration<qreal>(b.first - a.first).count();
        bool recent = std::chrono::steady_clock::now() - b.first < std::chrono::milliseconds(80);
        if (dt > 0.01 && recent)
        {
            qreal v = -(b.second - a.second) / dt;   // scroll pixels a second
            if (std::abs(v) > 200) { testFlingV = std::clamp<qreal>(v, -12000, 12000); testFlingAt = std::chrono::steady_clock::now(); }
        }
    }
    const bool held = std::chrono::steady_clock::now() - testPress.at >= std::chrono::milliseconds(450);
    testPress = TestPress();
    if (tap) testTap(x, y, held);
    ver++;
    host.redraw();
}

bool TestBattles::wheel(int steps)
{
    if (!testOpen) return false;
    testScroll = std::clamp<qreal>(testScroll + steps * testPitch, 0, testMaxScroll);
    ver++;
    host.redraw();
    return true;
}

bool TestBattles::quickTouch(int x, int y, bool& endNow)
{
    endNow = false;
    if (testDrawerKnob.contains(x, y))   // upright: open / close the problems drawer
    {
        testDrawerOpen = !testDrawerOpen;
        testDrawerClock.start();
        ver++;
        return true;
    }
    if (testQuickEnd.contains(x, y)) { endNow = true; return true; }
    for (int k = 0; k < TestProblems; k++)
        if (testQuickChips[k].contains(x, y))
        {
            for (TestMon& m : testMons)
                if (m.species == testFighting && m.form == testFightingForm)
                    m.problems ^= 1u << ((testFightingMine ? TestProblems : 0) + k);   // the side on the screen
            saveTestMons();
            ver++;
            return true;
        }
    return false;
}

bool TestBattles::quickHit(int x, int y) const
{
    if (testQuickEnd.contains(x, y) || testDrawerKnob.contains(x, y)) return true;
    for (const QRect& r : testQuickChips) if (r.contains(x, y)) return true;
    return false;
}

TestBattles::Hits TestBattles::hits() const
{
    Hits h;
    for (int i = 0; i < TestProblems; i++) h.chips[i] = testQuickChips[i];
    h.end = testQuickEnd;
    h.knob = testDrawerKnob;
    return h;
}

void TestBattles::setHits(const Hits& h)
{
    for (int i = 0; i < TestProblems; i++) testQuickChips[i] = h.chips[i];
    testQuickEnd = h.end;
    testDrawerKnob = h.knob;
}

void TestBattles::paint(QPainter& p, const AppView& v)
{
    paintTestBattles(p, v.winW, v.winH);
}

void TestQuickBar::paint(QPainter& p, const AppView& v)
{
    list.paintQuick(p, v.area, v.game.inBattle, battle.gameSubMenu(), battle.panelTop(v));
}

bool TestQuickBar::press(QPoint at)
{
    bool endNow = false;
    const u32 was = list.version();
    if (!list.quickTouch(at.x(), at.y(), endNow)) return false;
    if (endNow) endBattle();
    if (list.version() != was) host.redraw();
    return true;
}

QJsonObject TestBattles::state() const
{
    return QJsonObject{{"open", testOpen}, {"view", testView}, {"cursor", testCursor}, {"col", testCol}, {"rows", int(testMons.size())},
                       {"fighting", testFighting}, {"form", testFightingForm}, {"mine", testFightingMine},
                       {"turbo", testTurbo}, {"ending", testEnding}, {"chooser", testChoose}, {"drawer_open", testDrawerOpen},
                       // the quick bar's End test as last painted (window pixels; empty = not shown)
                       {"quick_end", QJsonArray{testQuickEnd.x(), testQuickEnd.y(), testQuickEnd.width(), testQuickEnd.height()}}};
}

// (no acts: tests drive Test battles through the control port's test_menu / test_wild / end_test.
// The answer names no control command: the player build must hold none of their names, check.py app)
QString TestBattles::act(const QJsonObject& args)
{
    return QString("test battles have no act '%1'").arg(args["act"].toString());
}
