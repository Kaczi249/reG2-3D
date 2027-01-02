// reG2-3D (turn 1012): MENU STYLE NEW — the main menu's own pages (the start page, PLAY, the high scores, and the
// results of a game that ended: dead, quit, area complete, bonus stage) laid out in the shell every menu shares (menu_shell.hpp). Included by menu.cpp inside PortMenu's unnamed namespace, after
// menu_modern.inl. The pages' options, their state and their input stay the frontend's (Source/Frontend.cpp): only
// where they are drawn and where the mouse finds them is new. MENU STYLE CLASSIC runs none of this.
//
// The page (its background is frontend_page.cpp's): the screen's photo in its own pixels on the left, the logo where
// the art has it (across the photo's edge), the menu in the column right of the photo under the logo. The start page's
// photo reaches the top; the other pages have the shell's header there (the title and the red rule).
// Every option is a row of the column: the name on the left, a value with its arrows on the right, the selected row
// under the shell's bar, which has the same ends on every row.

// The column: from past the photo (278 wide from the frame's left edge) to the frame's right margin, at most
// kFrontWidth wide. On a 4:3 screen that is 300 to 616 of the canvas.
const f32 kFrontColumn = 300.0f;
const f32 kFrontWidth = 530.0f;
// The results page has no photo: its rows and panels are in spans of their own (FrontSpan), which take the column's
// place for everything drawn after.
bool sFrontSpan;
f32 sFrontSpanLeft;
f32 sFrontSpanRight;
void FrontSpan(f32 left, f32 right)
{
    sFrontSpan = true;
    sFrontSpanLeft = left;
    sFrontSpanRight = right;
}

f32 FrontLeft()
{
    return sFrontSpan ? sFrontSpanLeft : PortMenuShell::FrameLeft() + kFrontColumn;
}

f32 FrontRight()
{
    if (sFrontSpan)
    {
        return sFrontSpanRight;
    }
    const f32 right = PortMenuShell::FrameRight() - PortMenuShell::kMargin;
    return right - FrontLeft() > kFrontWidth ? FrontLeft() + kFrontWidth : right;
}
const f32 kFrontInset = 14.0f;    // from the bar's ends to the text
const f32 kFrontArrowGap = 11.0f; // from a value to the middle of an arrow beside it
const f32 kFrontHintScale = 0.55f;

// The rows of the page drawn last, for the mouse.
struct FrontRow
{
    s32 mOption;
    f32 mTop;
    f32 mBottom;
    bool mValue;   // the row has a value: left of mValueMiddle steps it back, right of it forward
    f32 mValueLeft;
    f32 mValueMiddle;
};
FrontRow sFrontRows[8];
s32 sFrontRowCount;

// The pages a game ends on: the area's score table and the game's statistics (but for the bonus stage), then what to
// do next.
bool FrontResultsOf(const Frontend* pFrontend)
{
    // Turn 1214: under the autosave question the page is the question's (FrontDialog). The next area after AREA COMPLETE asks
    // it from here, and it was drawn as the old menu's, without rows for the mouse.
    if (pFrontend->mState == FrontendState::Delete_Player_Dialog_4)
    {
        return false;
    }
    const u16 page = pFrontend->mCurrentPageIdx;
    return page == MENUPAGE_DEAD || page == MENUPAGE_AREA_COMPLETE || page == MENUPAGE_BONUS_AREA || page == MENUPAGE_RESULTS_PLAYER_QUIT;
}

// reG2-3D (turn 1014): the pages a finished game ends on (GAME COMPLETE, NICE TRY): a line of text and MAIN MENU.
bool FrontEndOf(const Frontend* pFrontend)
{
    if (pFrontend->mState == FrontendState::Delete_Player_Dialog_4) // turn 1214: see FrontResultsOf
    {
        return false;
    }
    const u16 page = pFrontend->mCurrentPageIdx;
    return page == MENUPAGE_GAME_COMPLETE || page == MENUPAGE_NICE_TRY;
}

bool FrontPageOf(const Frontend* pFrontend)
{
    if (pFrontend == NULL || !Modern() || pFrontend->mState == FrontendState::Booting_Map_2)
    {
        return false;
    }
    const u16 page = pFrontend->mCurrentPageIdx;
    return page == MENUPAGE_START_MENU || page == MENUPAGE_PLAY || page == MENUPAGE_VIEW_HIGH_SCORE || FrontResultsOf(pFrontend) ||
           FrontEndOf(pFrontend) || pFrontend->mState == FrontendState::Delete_Player_Dialog_4;
}

// The red rule across the column, one shade and one thickness from end to end.
void FrontRule(f32 y)
{
    PortMenuShell::Rule(FrontLeft(), FrontRight(), y, PortMenuShell::kDarkRed);
}

void FrontFooterRule()
{
    PortMenuShell::Fill(FrontLeft(), PortMenuShell::kFooterRuleY, FrontRight(), PortMenuShell::kFooterRuleY + 1.0f, PortMenuShell::kLine,
                        0.14f);
}

// The shell's header across the frame: the title and the red rule (the art's logo is under the header, its Rockstar
// logo in the header's right end: frontend_page.cpp).
void FrontHeader(const wchar_t* pTitle)
{
    const f32 left = PortMenuShell::FrameLeft() + PortMenuShell::kMargin;
    const f32 right = PortMenuShell::FrameRight() - PortMenuShell::kMargin;
    PortMenuShell::Rule(left, right, PortMenuShell::kHeaderRuleY, PortMenuShell::kDarkRed);
    // A long title is drawn smaller, to end before the Rockstar logo (30 wide on the right margin).
    const f32 room = right - 44.0f - left;
    const f32 width = static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pTitle), gFrontendTitleFont));
    const f32 scale = width > room ? room / width : 1.0f;
    DrawPageTitle(pTitle, left, PortMenuShell::kTitleY + (1.0f - scale) * 12.0f, scale);
}

// The rows start under the art's logo (its pad ends at 144 of the page's 480).
const f32 kFrontRowsTop = 164.0f;
// The text's top in a row: the menu font's letters (its line is 16 at text scale 1) in the middle of the row.
f32 FrontTextY(f32 top, f32 height)
{
    return top + (height - 16.0f * sTextScale) / 2 - 16.0f * sTextScale * kModernInk;
}

// One option's row at the text scale set: its bar if selected, the name, and the value at the row's right end with the
// arrows that step it (shown on the selected row, where there is a step that way).
void FrontOption(s32 option, const wchar_t* pName, const wchar_t* pValue, bool prev, bool next, f32 top, f32 height, bool selected, bool dim)
{
    const s16 font = MenuFont();
    const f32 textY = FrontTextY(top, height);
    if (selected)
    {
        PortMenuShell::SelectedRow(FrontLeft(), top, FrontRight(), top + height, true);
    }
    Text(pName, FrontLeft() + kFrontInset, textY, font, selected, dim);
    FrontRow row = {option, top, top + height, false, 0.0f, 0.0f};
    if (pValue)
    {
        const f32 width = Width(pValue, font);
        const f32 right = FrontRight() - kFrontInset - kFrontArrowGap;
        const f32 x = right - width;
        Text(pValue, x, textY, font, selected, dim);
        if (selected && prev)
        {
            PortMenuShell::Arrow(x - kFrontArrowGap, top + height / 2, 9.0f, true, PortMenuShell::kRed);
        }
        if (selected && next)
        {
            PortMenuShell::Arrow(right + kFrontArrowGap, top + height / 2, 9.0f, false, PortMenuShell::kRed);
        }
        row.mValue = true;
        row.mValueLeft = x - 2 * kFrontArrowGap;
        row.mValueMiddle = x + width / 2;
    }
    if (option >= 0 && !dim && sFrontRowCount < GTA2_COUNTOF_S(sFrontRows))
    {
        sFrontRows[sFrontRowCount++] = row;
    }
}

// The text scale at which the widest of the rows (a name, the room of a value and its arrows after it) fits the bar.
f32 FrontFit(f32 scale, const f32* pWidths, s32 count)
{
    const f32 room = FrontRight() - FrontLeft() - 2 * kFrontInset;
    f32 widest = 0;
    for (s32 i = 0; i < count; i++)
    {
        widest = Max(widest, pWidths[i]);
    }
    return widest * scale > room ? room / widest : scale;
}

// The footer's hints, their right end on the column's.
void FrontHints(const Hint* pHints, s32 count)
{
    const f32 gap = 24;
    sScale = kFrontHintScale;
    f32 width = 0;
    for (s32 i = 0; i < count; i++)
    {
        width += HintAt(pHints[i], 0, 0, false) + (i ? gap : 0);
    }
    f32 x = FrontRight() / kFrontHintScale - width;
    const f32 y = (PortMenuShell::kFooterTextY - 5.0f) / kFrontHintScale;
    for (s32 i = 0; i < count; i++)
    {
        x += HintAt(pHints[i], x, y, true) + gap;
    }
    sScale = 1;
}

// SELECT and BACK (and CHANGE where the selected row has a value), by the device used last.
void FrontPageHints(bool change, bool back)
{
    using PortPrompts::kNoGlyph;
    const bool pad = PadMode();
    const bool touch = TouchHints();
    Hint hints[3];
    s32 count = 0;
    if (change && !touch)
    {
        const Hint hint = {{pad ? PortPrompts::kPadDpadLeft : PortPrompts::kKeyLeft, pad ? PortPrompts::kPadDpadRight : PortPrompts::kKeyRight},
                           pad ? L"D-PAD" : L"LEFT/RIGHT", L"CHANGE"};
        hints[count++] = hint;
    }
    const Hint select = {{touch ? kNoGlyph : (pad ? PortPrompts::kPadSouth : PortPrompts::kKeyEnter), kNoGlyph},
                         touch ? L"TAP" : (pad ? L"A" : L"ENTER"), L"SELECT"};
    hints[count++] = select;
    if (back)
    {
        const Hint hint = {{touch ? kNoGlyph : (pad ? PortPrompts::kPadEast : PortPrompts::kKeyEscape), kNoGlyph},
                           touch ? L"BACK" : (pad ? L"B" : L"ESC"), touch ? L"" : L"BACK"};
        hints[count++] = hint;
    }
    FrontHints(hints, count);
}

// A table of scores in a panel from top: lines of rank, name and score, the score's right end on the panel's.
f32 FrontScores(const ScoreTableLine* pLines, s32 count, f32 top, f32 lineStep)
{
    const s16 font = MenuFont();
    const f32 bottom = top + 8.0f + count * lineStep + 8.0f;
    PortMenuShell::Panel(FrontLeft(), top, FrontRight(), bottom);
    for (s32 i = 0; i < count; i++)
    {
        const f32 y = FrontTextY(top + 8.0f + i * lineStep, lineStep);
        wchar_t text[16];
        swprintf(text, L"%d", i + 1);
        Text(text, FrontLeft() + kFrontInset, y, font, false, true);
        const bool empty = pLines[i].mPlayerName[0] == 0;
        Text(empty ? gText_0x14->Find("hi_empt") : pLines[i].mPlayerName, FrontLeft() + kFrontInset + 26.0f * sTextScale, y, font, false, empty);
        swprintf(text, L"%d", pLines[i].mScore);
        Text(text, FrontRight() - kFrontInset - Width(text, font), y, font, false, empty);
    }
    return bottom;
}

void FrontStart(Frontend* pFrontend, MenuPage* pPage)
{
    FrontRule(kFrontRowsTop - 8.0f);
    const s16 font = MenuFont();
    f32 widths[3];
    for (s32 i = 0; i < 3; i++)
    {
        widths[i] = Width(pPage->mOptionsArray[i].mOptionNameStr, font) / sTextScale;
    }
    // The start page's options at the font's own size (21 lines against the pages' 16).
    TextScaleScope scale(FrontFit(21.0f / 16.0f, widths, 3));
    const f32 height = 34.0f;
    f32 top = kFrontRowsTop + 12.0f;
    for (s32 i = 0; i < pPage->mNumberOfOptions; i++)
    {
        const MenuItem& item = pPage->mOptionsArray[i];
        if (item.mIsUnlocked)
        {
            FrontOption(i, item.mOptionNameStr, NULL, false, false, top, height, i == pPage->mCurrentOptionIdx, false);
            top += height;
        }
    }
    FrontFooterRule();
    wchar_t version[64];
    PortOptionsMenu::VersionText(version);
    const f32 versionY = PortMenuShell::kFooterTextY - 5.0f;
    DrawStringDefaultPalette(version, Fx(FrontLeft()), Fx(versionY), gFrontendFont7, Fx(1.0f));
    PortOptionsMenu::DrawUpdateAt(version, gFrontendFont7, static_cast<s32>(FrontLeft()), static_cast<s32>(versionY));
    (void)pFrontend;
}

void FrontPlay(Frontend* pFrontend, MenuPage* pPage)
{
    const bool typing = pFrontend->mState == FrontendState::User_Typing_New_Player_Name_3;
    FrontHeader(typing ? gText_0x14->Find("entrnam") : pFrontend->mMenuPagesArray[MENUPAGE_START_MENU].mOptionsArray[0].mOptionNameStr);

    // The values: the player's name (or number), the area's number and the bonus stage's letter.
    wchar_t values[5][64] = {};
    bool hasValue[5] = {true, false, false, false, false};
    const u16 player = pPage->mOptionsArray[0].mHorizontalSelectedIdx;
    if (typing)
    {
        wcscpy(values[0], pFrontend->mCurrPlyrName);
    }
    else if (gPlyDat->mPlyrStats[player].mstrPlayerName[0])
    {
        wcscpy(values[0], gPlyDat->mPlyrStats[player].mstrPlayerName);
    }
    else
    {
        swprintf(values[0], L"%d", player);
    }
    for (s32 i = 3; i <= 4; i++)
    {
        // The stage's badge (elements 0 and 1) is up while there is a stage to choose; its text is element 2 or 3.
        if (pPage->mOptionsArray[i].mIsUnlocked && pPage->mElementsArray[i - 3].mIsItDisplayed)
        {
            wchar_t* pText;
            pFrontend->GetElementText(MENUPAGE_PLAY, static_cast<u16>(i - 1), &pText);
            wcsncpy(values[i], pText, 63);
            hasValue[i] = true;
        }
    }

    const s16 font = MenuFont();
    f32 widths[5];
    for (s32 i = 0; i < 5; i++)
    {
        widths[i] = (Width(pPage->mOptionsArray[i].mOptionNameStr, font) +
                     (hasValue[i] ? Width(i == 0 ? L"WWWWWWWW" : values[i], font) + 3 * kFrontArrowGap + 10.0f : 0.0f)) / sTextScale;
    }
    const s32 current = pPage->mCurrentOptionIdx;
    const f32 height = 26.0f;
    f32 top = kFrontRowsTop;
    {
        TextScaleScope scale(FrontFit(1.0f, widths, 5));
        for (s32 i = 0; i < pPage->mNumberOfOptions && i < 5; i++)
        {
            const MenuItem& item = pPage->mOptionsArray[i];
            const bool selected = i == current;
            bool prev = false;
            bool next = false;
            if (i == 0 && !typing)
            {
                prev = bIsLeftRightLoopEnabled || player > 0;
                next = bIsLeftRightLoopEnabled || player < item.mHorizontalMaxIdx;
            }
            else if (i == 3)
            {
                prev = pFrontend->mHasPrevMainStage;
                next = pFrontend->mHasNextMainStage;
            }
            else if (i == 4)
            {
                prev = pFrontend->mHasPrevBonusStage;
                next = pFrontend->mHasNextBonusStage;
            }
            FrontOption(i, item.mOptionNameStr, hasValue[i] ? values[i] : NULL, prev, next, top, height, selected, !item.mIsUnlocked);
            if (i == 0 && typing && pFrontend->mCursorBlink)
            {
                // The cursor after the typed name, in the arrow's room.
                Text(L"_", FrontRight() - kFrontInset - kFrontArrowGap, FrontTextY(top, height), font, true, false);
            }
            top += height;
            if (i == 2)
            {
                top += 8.0f; // the two rows that start a game stand apart
            }
        }
    }

    // The room under the rows is kept free (the stage's scores are on VIEW HIGH SCORES' page).
    FrontFooterRule();
    if (typing)
    {
        // The original page's hints, with the keys' pictures (PortOptionsMenu::DrawKeyHint): ENTER and BACKSPACE.
        const s16 x = static_cast<s16>(FrontLeft());
        s32 last = pFrontend->DrawKeyHint(2, x, 441, pFrontend->mFontType, 0xFFFF);
        pFrontend->DrawKeyHint(11, static_cast<u16>(x + last), 441, pFrontend->mFontType, 0xFFFF);
        last = pFrontend->DrawKeyHint(3, x, 456, pFrontend->mFontType, 0xFFFF);
        pFrontend->DrawKeyHint(10, static_cast<u16>(x + last), 456, pFrontend->mFontType, 0xFFFF);
    }
    else if (current == 0)
    {
        // ENTER: the name is typed (the original's hint), beside the device's CHANGE.
        const u16 x = static_cast<u16>(FrontLeft());
        const s32 last = pFrontend->DrawKeyHint(2, x, 444, pFrontend->mFontType, 0xFFFF);
        pFrontend->DrawKeyHint(8, static_cast<u16>(x + last), 444, pFrontend->mFontType, 0xFFFF);
    }
    else
    {
        FrontPageHints(hasValue[current < 5 ? current : 0], true);
    }
}

void FrontScoresPage(Frontend* pFrontend, MenuPage* pPage)
{
    FrontHeader(pFrontend->mMenuPagesArray[MENUPAGE_PLAY].mOptionsArray[2].mOptionNameStr);
    wchar_t name[64] = {};
    wchar_t value[64] = {};
    wchar_t* pText;
    pFrontend->GetOptionText(MENUPAGE_VIEW_HIGH_SCORE, 0, &pText);
    wcsncpy(name, pText, 63);
    pFrontend->GetElementText(MENUPAGE_VIEW_HIGH_SCORE, 1, &pText);
    wcsncpy(value, pText, 63);
    const s16 font = MenuFont();
    const f32 width = (Width(name, font) + Width(value, font) + 3 * kFrontArrowGap + 10.0f) / sTextScale;
    const u8 table = pFrontend->mHiscoreTableIdx;
    f32 top = kFrontRowsTop;
    {
        TextScaleScope scale(FrontFit(1.0f, &width, 1));
        FrontOption(0, name, value, bIsLeftRightLoopEnabled || table > 0, bIsLeftRightLoopEnabled || table < 11, top, 26.0f, true, false);
    }
    // The table shown, as Frontend::DrawMenu picks it: the three areas, then each area's three bonus stages.
    const HighScoreTable* pTable = table < 3   ? &gPlyDat->mStageScores[table][0]
                                   : table < 6 ? &gPlyDat->mStageScores[0][table - 2]
                                   : table < 9 ? &gPlyDat->mStageScores[1][table - 5]
                                               : &gPlyDat->mStageScores[2][table - 8];
    FrontScores(pTable->mScoreTableLine, 5, top + 26.0f + 12.0f, 26.0f);
    FrontFooterRule();
    FrontPageHints(true, true);
    (void)pPage;
}

// ---- The results of a game that ended (dead, quit, area complete, bonus stage) ----
// Two columns between the shell's margins under the header: on the left the art's badge (the logo, or R.I.P. — drawn
// with the background, frontend_page.cpp) and under it what to do next; on the right the game's statistics against
// the player's best, and the area's score table under them. The bonus stage has its score, its table and its rating.
const f32 kResultsGap = 16.0f;
const f32 kResultsTop = PortMenuShell::kContentTop + 4.0f;

// The left column's right end: two fifths of the page, wide enough for an option, no wider than the badge's own size.
f32 ResultsSplit()
{
    f32 width = (PortMenuShell::Right() - PortMenuShell::Left()) * 0.40f;
    width = width < 236.0f ? 236.0f : (width > 330.0f ? 330.0f : width);
    return PortMenuShell::Left() + width;
}

// The badge's place: the left column's width, in the art's shape (347 x 91).
void ResultsBadge(f32* pRect)
{
    pRect[0] = PortMenuShell::Left();
    pRect[1] = kResultsTop;
    pRect[2] = ResultsSplit();
    pRect[3] = kResultsTop + (pRect[2] - pRect[0]) * 91.0f / 347.0f;
}

struct ResultStat
{
    const wchar_t* mName;
    wchar_t mLast[24];
    wchar_t mBest[24];
};

void ResultStatSet(ResultStat* pStat, const char* pTextId, s32 last, s32 best, bool money)
{
    pStat->mName = gText_0x14->Find(pTextId);
    // No "$" before the money: the menu font's is a speck beside its digits.
    (void)money;
    swprintf(pStat->mLast, L"%d", last);
    swprintf(pStat->mBest, L"%d", best);
}

s32 ResultBest(u8 stage, s32 offset)
{
    s32 value = 0;
    memcpy(&value, &gPlyDat->mBestStats[stage].mBestStatistics[offset], sizeof(value));
    return value;
}

// The game's statistics as Frontend::DrawLastAndBestStats lists them, in a panel from top: a name, the game's number
// (red) and the player's best, the numbers' right ends in two columns. Sets the text scale at which the widest row
// fits; the panel's bottom.
f32 ResultsStats(u8 stage, f32 left, f32 right, f32 top, f32* pScale)
{
    const s16 font = MenuFont();
    ResultStat stats[7];
    s32 count = 0;
    ResultStatSet(&stats[count++], "carjack", gGameSession.GetStatistic(5), ResultBest(stage, 20), false);
    ResultStatSet(&stats[count++], "car_cst", gGameSession.GetCarDamageCost(), gPlyDat->mBestCarDamageCost[stage], true);
    ResultStatSet(&stats[count++], "run_ovr", gGameSession.GetStatistic(6), ResultBest(stage, 24), false);
    ResultStatSet(&stats[count++], "murder", gGameSession.GetStatistic(7), ResultBest(stage, 28), false);
    if (!bIsFrench)
    {
        ResultStatSet(&stats[count++], "cop_kl", gGameSession.GetStatistic(8), ResultBest(stage, 32), false);
    }
    ResultStatSet(&stats[count++], "gng_kl", gGameSession.GetStatistic(9), ResultBest(stage, 36), false);
    ResultStatSet(&stats[count++], "evsnrtg", gGameSession.GetEvasionRating(), gPlyDat->mBestEvasionRating[stage], false);
    const wchar_t* pLast = gText_0x14->Find("last");
    const wchar_t* pBest = gText_0x14->Find("best");

    // At text scale 1: the widest name and the widest number (or column head).
    f32 name = 0;
    f32 number = Max(Width(pLast, font), Width(pBest, font)) / sTextScale;
    for (s32 i = 0; i < count; i++)
    {
        name = Max(name, Width(stats[i].mName, font) / sTextScale);
        number = Max(number, Max(Width(stats[i].mLast, font), Width(stats[i].mBest, font)) / sTextScale);
    }
    const f32 column = number + 18.0f;
    const f32 room = right - left - 2 * kFrontInset;
    const f32 fit = room / (name + 2 * column);
    *pScale = fit < 0.9f ? fit : 0.9f;

    TextScaleScope scale(*pScale);
    const f32 head = 22.0f;
    const f32 step = 25.0f;
    const f32 bottom = top + 8.0f + head + count * step + 8.0f;
    PortMenuShell::Panel(left, top, right, bottom);
    const f32 bestRight = right - kFrontInset;
    const f32 lastRight = bestRight - column * *pScale;
    f32 y = top + 8.0f;
    Text(pLast, lastRight - Width(pLast, font), FrontTextY(y, head), font, false, true);
    Text(pBest, bestRight - Width(pBest, font), FrontTextY(y, head), font, false, true);
    y += head;
    PortMenuShell::Fill(left + kFrontInset, y - 1.0f, right - kFrontInset, y, PortMenuShell::kLine, 0.14f);
    for (s32 i = 0; i < count; i++)
    {
        const f32 textY = FrontTextY(y, step);
        Text(stats[i].mName, left + kFrontInset, textY, font);
        Text(stats[i].mLast, lastRight - Width(stats[i].mLast, font), textY, font, true, false);
        Text(stats[i].mBest, bestRight - Width(stats[i].mBest, font), textY, font);
        y += step;
    }
    return bottom;
}

// A text on as many lines as it takes between left and right, broken at its spaces; the y after its last line.
f32 FrontWrapped(const wchar_t* pText, f32 left, f32 right, f32 top, f32 step, bool dim)
{
    const s16 font = MenuFont();
    wchar_t line[200];
    size_t length = 0;
    f32 y = top;
    while (*pText)
    {
        const wchar_t* pEnd = pText;
        while (*pEnd && *pEnd != L' ' && *pEnd != L'\n')
        {
            pEnd++;
        }
        wchar_t trial[200];
        size_t n = length;
        memcpy(trial, line, length * sizeof(wchar_t));
        if (n)
        {
            trial[n++] = L' ';
        }
        for (const wchar_t* p = pText; p < pEnd && n < 198; p++)
        {
            trial[n++] = *p;
        }
        trial[n] = 0;
        if (length && Width(trial, font) > right - left)
        {
            line[length] = 0;
            Text(line, left, y, font, false, dim);
            y += step;
            length = 0;
            continue; // the word again, at the start of the next line
        }
        memcpy(line, trial, (n + 1) * sizeof(wchar_t));
        length = n;
        pText = pEnd;
        if (*pText == L'\n' && length)
        {
            Text(line, left, y, font, false, dim);
            y += step;
            length = 0;
        }
        if (*pText)
        {
            pText++;
        }
    }
    if (length)
    {
        line[length] = 0;
        Text(line, left, y, font, false, dim);
        y += step;
    }
    return y;
}

void FrontResults(Frontend* pFrontend, MenuPage* pPage)
{
    const u16 page = pFrontend->mCurrentPageIdx;
    const bool bonusPage = page == MENUPAGE_BONUS_AREA;
    // The stage played, as Frontend::DrawMenu finds it.
    u8 stage = 0;
    u8 bonus = 0;
    if (!gGameSession.IsBonusStage())
    {
        stage = gGameSession.GetMainStageIdx();
    }
    else
    {
        gGameSession.DecodeStage(gGameSession.GetStage(), &stage, &bonus);
    }
    wchar_t title[64] = {};
    if (bonusPage)
    {
        swprintf(title, L"%s %c", gText_0x14->Find("bonslev"), 3 * stage + bonus + 64);
    }
    else
    {
        wcsncpy(title, pPage->mElementsArray[0].mElementNameStr, 63);
    }
    FrontHeader(title);

    const f32 left = PortMenuShell::Left();
    const f32 right = PortMenuShell::Right();
    const f32 split = ResultsSplit();
    const s16 font = MenuFont();
    f32 badge[4];
    ResultsBadge(badge);

    // What to do next, under the badge. A locked option is not there, but for the one the original shows greyed (the
    // save to load).
    FrontSpan(left, split);
    {
        const s32 greyed = bonusPage ? -1 : (page == MENUPAGE_AREA_COMPLETE ? 1 : 0);
        f32 widths[8];
        s32 count = 0;
        for (s32 i = 0; i < pPage->mNumberOfOptions && i < 8; i++)
        {
            widths[count++] = Width(pPage->mOptionsArray[i].mOptionNameStr, font) / sTextScale;
        }
        TextScaleScope scale(FrontFit(1.0f, widths, count));
        const f32 height = 26.0f;
        f32 top = badge[3] + 14.0f;
        for (s32 i = 0; i < pPage->mNumberOfOptions && i < 8; i++)
        {
            const MenuItem& item = pPage->mOptionsArray[i];
            if (!item.mIsUnlocked && i != greyed)
            {
                continue;
            }
            FrontOption(i, item.mOptionNameStr, NULL, false, false, top, height, item.mIsUnlocked && i == pPage->mCurrentOptionIdx,
                        !item.mIsUnlocked);
            top += height;
        }
    }

    // The numbers, in the right column.
    const f32 column = split + kResultsGap;
    FrontSpan(column, right);
    f32 top = kResultsTop;
    f32 textScale = 0.9f;
    if (bonusPage)
    {
        // The bonus stage's score (the page's elements 1 and 2: the word and the number).
        TextScaleScope scale(textScale);
        const f32 height = 26.0f;
        PortMenuShell::Panel(column, top, right, top + height + 16.0f);
        const f32 textY = FrontTextY(top + 8.0f, height);
        const wchar_t* pScore = pPage->mElementsArray[2].mElementNameStr;
        Text(pPage->mElementsArray[1].mElementNameStr, column + kFrontInset, textY, font);
        Text(pScore, right - kFrontInset - Width(pScore, font), textY, font, true, false);
        top += height + 16.0f + 10.0f;
    }
    else
    {
        top = ResultsStats(stage, column, right, top, &textScale) + 10.0f;
    }
    {
        TextScaleScope scale(textScale);
        top = FrontScores(gPlyDat->mStageScores[stage][bonus].mScoreTableLine, 3, top, 27.0f) + 12.0f;
        const s16 rating = bonusPage ? gGameSession.GetBonusRatingTextIdx() : 0;
        if (rating)
        {
            char id[12];
            snprintf(id, sizeof(id), "%d", rating);
            FrontWrapped(gText_0x14->Find(id), column + kFrontInset, right - kFrontInset, top, 16.0f * textScale + 5.0f, false);
        }
    }

    // The footer across the page; the options' column is left as the span the mouse looks in.
    FrontSpan(left, right);
    FrontFooterRule();
    FrontPageHints(false, false);
    FrontSpan(left, split);
}

// reG2-3D (turn 1014): GAME COMPLETE and NICE TRY: under the art's band of photos with the logo (frontend_page.cpp)
// a red rule, the page's line in the title font in the middle (smaller if it is too long for the page), and its one
// option, MAIN MENU, on the shell's bar under it.
const f32 kEndBannerBottom = 220.0f;
void FrontEnd(Frontend* pFrontend, MenuPage* pPage)
{
    const f32 left = PortMenuShell::Left();
    const f32 right = PortMenuShell::Right();
    const f32 middle = (PortMenuShell::FrameLeft() + PortMenuShell::FrameRight()) / 2;
    FrontSpan(left, right);
    FrontRule(kEndBannerBottom + 14.0f);
    wchar_t* pText = pPage->mElementsArray[0].mElementNameStr;
    const f32 width = static_cast<f32>(Frontend::GetMaxTextWidth(pText, gFrontendTitleFont));
    const f32 room = right - left - 2 * kFrontInset;
    const f32 scale = width > room ? room / width : 1.0f;
    DrawPageTitle(pText, middle - width * scale / 2, kEndBannerBottom + 52.0f, scale);
    {
        const MenuItem& item = pPage->mOptionsArray[0];
        const f32 half = Max(130.0f, Width(item.mOptionNameStr, MenuFont()) / 2 + kFrontInset + 20.0f);
        FrontSpan(middle - half, middle + half);
        const f32 top = kEndBannerBottom + 112.0f;
        const f32 height = 30.0f;
        PortMenuShell::SelectedRow(FrontLeft(), top, FrontRight(), top + height, true);
        const wchar_t* pName = item.mOptionNameStr;
        Text(pName, middle - Width(pName, MenuFont()) / 2, FrontTextY(top, height), MenuFont(), true, false);
        if (sFrontRowCount < GTA2_COUNTOF_S(sFrontRows))
        {
            const FrontRow row = {0, top, top + height, false, 0.0f, 0.0f};
            sFrontRows[sFrontRowCount++] = row;
        }
    }
    const f32 spanLeft = FrontLeft();
    const f32 spanRight = FrontRight();
    FrontSpan(left, right);
    FrontFooterRule();
    FrontPageHints(false, false);
    FrontSpan(spanLeft, spanRight);
    (void)pFrontend;
}

// reG2-3D (turn 1014): a question over one of the main menu's pages (a new game that would replace the autosave): the
// shell's header with its title, the question in a panel at the head of the column, and the two answers as rows
// under it (options 0 and 1, for the mouse).
void FrontDialog(const wchar_t* pTitle, const wchar_t* pQuestion, const wchar_t* pFirst, const wchar_t* pSecond, s32 selected)
{
    FrontHeader(pTitle);
    FrontRule(kFrontRowsTop - 8.0f);
    const f32 step = 19.0f;
    f32 top = kFrontRowsTop + 8.0f;
    // The panel is drawn first, so the question is measured by a pass far off the page.
    const f32 height = FrontWrapped(pQuestion, FrontLeft() + kFrontInset, FrontRight() - kFrontInset, -4000.0f, step, false) + 4000.0f;
    PortMenuShell::Panel(FrontLeft(), top, FrontRight(), top + height + 20.0f);
    FrontWrapped(pQuestion, FrontLeft() + kFrontInset, FrontRight() - kFrontInset, top + 10.0f, step, false);
    top += height + 20.0f + 12.0f;
    const f32 row = 26.0f;
    FrontOption(0, pFirst, NULL, false, false, top, row, selected == 0, false);
    FrontOption(1, pSecond, NULL, false, false, top + row, row, selected == 1, false);
    FrontFooterRule();
    FrontPageHints(false, true);
}
