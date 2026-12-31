// reG2-3D (turn 1011): MENU STYLE NEW — the settings menu's pages laid out in the shell every menu shares
// (menu_shell.hpp). Included by menu.cpp inside PortMenu's unnamed namespace, after the classic layout it stands
// beside: the pages' items, values, settings and saves are menu.cpp's own, only where they go and how the input moves
// between them is new. MENU STYLE CLASSIC runs none of this.
//
// The pages:
//   - the options: the categories in a column on the left (every options page and subpage of the classic menu, in one
//     flat list), the selected category's settings in the panel beside it, their help in a strip at the panel's foot;
//   - the pause menu: one row of tabs under the header (MAP, BRIEF, STATS, LOAD, OPTIONS, GAME), the tab's page under it;
//   - the saves: the cities as tabs in the panel's head, the saves in columns;
//   - a list of actions or a question (the GAME tab, LOAD GAME's warning, DELETE SAVE, QUIT GAME): a panel in the
//     middle of the page.
// Every page's rows are the same: the name on the left, the value in one column, the selected row under a bar; a page
// with more rows than its panel shows scrolls.

// The pages' text against the classic menu's (the rows are closer: more of them fit beside the categories).
const f32 kBodyScale = 0.8f;
// The menu font's letters stand this much of its line under the line's middle: taken off a row's text, they are in
// the middle of the row and of its selection bar.
const f32 kModernInk = 0.075f;
const f32 kModernRow = 15.0f;
const f32 kModernMinRow = 13.0f;
// A group's title above its first row, the space before it, and the space before a row set apart.
const f32 kModernTitle = 14.0f;
const f32 kModernTitleGap = 7.0f;
const f32 kModernGap = 7.0f;
const f32 kModernSlider = 80.0f;
const f32 kModernSliderGap = 10.0f;
const f32 kModernHelpStep = 13.0f;
// A list of actions' panel, in the middle of the page.
const f32 kModernListLeft = 80.0f;
const f32 kModernListRight = 560.0f;
// reG2-3D (turn 1020): a list's rows stand further apart than the options' (GAME, the quit question: a few rows in
// a panel of their own read as one block at the options' step).
const f32 kModernListRow = 22.0f;
// reG2-3D (turn 1057): under a finger (the touch controls are shown) the rows stand half as far apart again: a row of
// 15 canvas units is 13 dp high on a phone, too low to tap one and not its neighbour. Fewer fit: the page scrolls.
const f32 kTouchRow = 22.0f;
const f32 kTouchListRow = 30.0f;
f32 ModernRow()
{
    return TouchHints() ? kTouchRow : kModernRow;
}
f32 ModernMinRow()
{
    return TouchHints() ? kTouchRow : kModernMinRow;
}
f32 ModernListRow()
{
    return TouchHints() ? kTouchListRow : kModernListRow;
}
// The tab row: from one label to the next.
const f32 kModernTabGap = 30.0f;

// The categories in the options' column: every options page of the classic menu but CONTROLS (a list of its own
// categories there, which stand in the column here).
const Page kModernPages[] = {kGamePage,    kPlayerPage,  kWorldPage,  kGraphicsPage, kEffectsPage,   kCameraPage,     kDisplayPage,
                             kMinimapPage, kSoundPage,   kGeneralPage, kAimingPage,  kPadPage,       kPadLayoutPage, kKeyBindingsPage,
#if defined(REG2_VR)
                             kVrPage, // reG2-3D (PLAN-VR)
#endif
};
const s32 kNumModernPages = GTA2_COUNTOF_S(kModernPages);

// The tab row's order, and each tab's name (by PauseTab).
const PauseTab kModernTabs[kNumPauseTabs] = {kMapTab, kBriefTab, kStatsTab, kLoadTab, kOptionsTab, kGameTab};
const wchar_t* const kModernTabNames[kNumPauseTabs] = {L"LOAD", L"BRIEF", L"MAP", L"STATS", L"OPTIONS", L"GAME"};

// The text's size while a page is measured or drawn.
struct TextScaleScope
{
    f32 mOld;
    explicit TextScaleScope(f32 scale) : mOld(sTextScale)
    {
        sTextScale = scale;
    }
    ~TextScaleScope()
    {
        sTextScale = mOld;
    }
};

bool Modern()
{
    return PortMenuShell::Active();
}

bool IsOptionsPage(Page page)
{
    for (s32 i = 0; i < kNumModernPages; i++)
    {
        if (kModernPages[i] == page)
        {
            return true;
        }
    }
    return false;
}

// The categories shown (a network game has no GAME pages), and whether each starts a new cluster of the column.
s32 ModernCategories(Page* pPages, bool* pGaps)
{
    s32 n = 0;
    for (s32 i = 0; i < kNumModernPages; i++)
    {
        const Page page = kModernPages[i];
        if ((sNetwork && (page == kGamePage || page == kPlayerPage || page == kWorldPage)) || !PageShown(page))
        {
            continue;
        }
        pPages[n] = page;
        pGaps[n] = n && (page == kGraphicsPage || page == kSoundPage || page == kGeneralPage || page == kVrPage);
        n++;
    }
    return n;
}

const wchar_t* CategoryName(Page page)
{
    return Translate(page == kGeneralPage ? L"CONTROLS" : (page == kPadPage ? L"GAMEPAD" : kTitles[page]));
}

// The category the options show: the last one opened, the first if a network game took it away.
Page ModernOptionsPage()
{
    Page pages[kNumModernPages];
    bool gaps[kNumModernPages];
    const s32 count = ModernCategories(pages, gaps);
    for (s32 i = 0; i < count; i++)
    {
        if (pages[i] == sOptionsPage)
        {
            return sOptionsPage;
        }
    }
    return pages[0];
}

// The page the classic menu would be on where the new one has none: its list of the options pages (the frontend's
// OPTIONS, the pause menu's OPTIONS tab) and CONTROLS' list of categories are the column. Also after MENU STYLE was
// changed with the menu open.
void ModernNormalize()
{
    if (sPage == kControlsPage)
    {
        sPage = kGeneralPage;
    }
    if (sPage == kMainPage && (!sPauseTabsActive || sPauseTab == kOptionsTab))
    {
        sPage = ModernOptionsPage();
        sSideFocus = true;
    }
    if (IsOptionsPage(sPage))
    {
        sOptionsPage = sPage;
    }
}

// The classic page's items without the rows the shell stands in for: the links to the other options pages (the
// column), and BACK (Escape, the right mouse button and the footer's hint; a question keeps its CANCEL).
s32 ModernFilter(Page page, Item* pItems, s32 count)
{
    if (!IsOptionsPage(page) && page != kSavesPage)
    {
        return count;
    }
    s32 n = 0;
    for (s32 i = 0; i < count; i++)
    {
        const Item& item = pItems[i];
        if (item.mKind == kGoTo || (item.mKind == kBack && !item.mArg))
        {
            continue;
        }
        pItems[n] = item;
        if (!n)
        {
            pItems[n].mGap = false;
        }
        n++;
    }
    return n;
}

Result ModernBack()
{
    if (sPage == kDeletePage)
    {
        return BackDelete();
    }
    if (sPauseTabsActive && sPauseTabBar)
    {
        return kClosed;
    }
    if (IsOptionsPage(sPage))
    {
        // The settings back to their category, the categories to the tab row or out of the options.
        if (!sSideFocus)
        {
            sSideFocus = true;
            return kWentBack;
        }
        if (sPauseTabsActive)
        {
            sPauseTabBar = true;
            return kWentBack;
        }
        return kClosed;
    }
    if (sPauseTabsActive)
    {
        const Page home = TabRootPage(sPauseTab);
        if (sPage == home)
        {
            sPauseTabBar = true;
            return kWentBack;
        }
        sPage = home;
        return kWentBack;
    }
    return kClosed;
}

s32 ModernTabPosition(PauseTab tab)
{
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        if (kModernTabs[i] == tab)
        {
            return i;
        }
    }
    return 0;
}

// What the tab row and the categories do with an input; false for a page's own rows (menu.cpp's HandleInput).
bool ModernInput(Input input, Result* pResult)
{
    ModernNormalize();
    *pResult = kNothing;
    if (sPauseTabsActive && sPauseTabBar)
    {
        switch (input)
        {
            case kLeft:
            case kRight:
            {
                const s32 position = ModernTabPosition(sPauseTab) + (input == kRight ? 1 : kNumPauseTabs - 1);
                SelectPauseTab(kModernTabs[position % kNumPauseTabs]);
                *pResult = input == kLeft ? kLowered : kRaised;
                return true;
            }
            case kDown:
            case kSelect:
            {
                Item items[kMaxItems];
                const s32 count = Items(sPage, items);
                if (count > 0 && !(count == 1 && items[0].mKind == kUnavailable))
                {
                    sPauseTabBar = false;
                    *pResult = kEntered;
                }
                return true;
            }
            case kCancel:
                *pResult = ModernBack();
                return true;
            default:
                return true;
        }
    }
    if (IsOptionsPage(sPage) && sSideFocus)
    {
        Page pages[kNumModernPages];
        bool gaps[kNumModernPages];
        const s32 count = ModernCategories(pages, gaps);
        s32 index = 0;
        while (index < count - 1 && pages[index] != sPage)
        {
            index++;
        }
        switch (input)
        {
            case kUp:
            case kDown:
                sPage = pages[(index + (input == kDown ? 1 : count - 1)) % count];
                sOptionsPage = sPage;
                *pResult = input == kUp ? kMovedUp : kMovedDown;
                return true;
            case kRight:
            case kSelect:
            {
                Item items[kMaxItems];
                const s32 rows = Items(sPage, items);
                if (rows > 0)
                {
                    sSideFocus = false;
                    sSelected[sPage] = sSelected[sPage] >= 0 && sSelected[sPage] < rows ? sSelected[sPage] : 0;
                    sColumn = PadMode() ? kPadColumn : kKeyColumn;
                    *pResult = kEntered;
                }
                return true;
            }
            case kCancel:
                *pResult = ModernBack();
                return true;
            default:
                return true;
        }
    }
    if (sPage == kSavesPage)
    {
        // A city without a save has no row: the cities and Back still work.
        Item items[kMaxItems];
        if (Items(sPage, items) <= 0)
        {
            if (input == kLeft || input == kRight)
            {
                *pResult = ChangeTab(sTab + (input == kLeft ? -1 : 1), input == kLeft ? -1 : 1);
            }
            else if (input == kCancel)
            {
                *pResult = Back();
            }
            return true;
        }
    }
    return false;
}

// Where the page is in the canvas, beside menu.cpp's Layout (the rows' items, tops and columns).
struct ModernView
{
    bool mTabs;    // the pause menu's tab row is over the page
    f32 mTop;      // the page's area
    f32 mBottom;
    bool mOptions; // the categories' column and the settings' panel
    Page mCats[kNumModernPages];
    bool mCatGaps[kNumModernPages];
    f32 mCatY[kNumModernPages];
    s32 mNumCats;
    f32 mSideRight;
    bool mPanelDrawn;
    f32 mPanel[4];
    f32 mRowLeft; // the selected row's bar
    f32 mRowRight;
    f32 mRowsTop; // the rows' window: one outside it is not drawn
    f32 mRowsBottom;
    f32 mScroll;
    f32 mTotal;
    f32 mHelpY;     // the help's first line; 0 without a help strip
    f32 mQuestionY; // a question's first line; 0 without one
    f32 mHeadY;     // the columns' headings (the bindings, the saves)
    bool mCentred;  // the question and the help centred in the panel
    bool mRows;     // the page has rows of its own
};

// KEYBINDINGS' rows against the body's size: its four columns are fitted into the panel (ModernLayout), whatever the
// language's and the pad's names are.
f32 sKeysFit = 1.0f;

// Each page's scroll, kept while the menu is open.
f32 sModernScroll[kNumPages];

bool ModernRowVisible(const Layout& layout, const ModernView& view, s32 i)
{
    return layout.mY[i] >= view.mRowsTop - 0.5f &&
           layout.mY[i] + Height(layout.mItems[i], layout.mLineStep) <= view.mRowsBottom + 0.5f;
}

f32 ModernTextOffset(const Item& item)
{
    Slider slider;
    return GetSlider(item, &slider) ? kModernSlider + kModernSliderGap : 0;
}

// The question over a page's choices, in the player's language; false without one.
bool ModernQuestion(wchar_t* pOut, size_t size)
{
    if (sPage == kLoadPage)
    {
        PortSettings::Format(pOut, size, L"%ls", Translate(L"PROGRESS SINCE YOUR LAST SAVE WILL BE LOST"));
        return true;
    }
    if (sPage == kDeletePage)
    {
        PortSettings::Format(pOut, size, Translate(L"DELETE %ls?"), sDeleteName);
        return true;
    }
    return false;
}

// A text on up to two lines of about the same length within width, each centred on middle or starting at x; smaller
// if a line is still wider. Draws if asked; the lines it takes.
s32 ModernLines(const wchar_t* pText, f32 x, f32 y, f32 width, bool centre, bool dim, bool draw)
{
    const s16 font = MenuFont();
    wchar_t first[PortSettings::kMaxText + 1];
    wcsncpy(first, pText, PortSettings::kMaxText);
    first[PortSettings::kMaxText] = 0;
    const wchar_t* pSecond = L"";
    const s32 split = Width(first, font) > width ? BalancedSplit(first, 0) : -1;
    if (split >= 0)
    {
        first[split] = 0;
        pSecond = first + split + 1;
    }
    const s32 lines = pSecond[0] ? 2 : 1;
    if (!draw)
    {
        return lines;
    }
    const f32 longest = Max(Width(first, font), Width(pSecond, font));
    TextScaleScope fit(longest > width ? sTextScale * width / longest : sTextScale);
    const f32 middle = x + width / 2;
    Text(first, centre ? middle - Width(first, font) / 2 : x, y, font, false, dim);
    if (pSecond[0])
    {
        Text(pSecond, centre ? middle - Width(pSecond, font) / 2 : x, y + kModernHelpStep, font, false, dim);
    }
    return lines;
}

// The saves page's city tabs in the panel's head: where each starts and its width.
void ModernCityTabs(const ModernView& view, f32* pX, f32* pWidths, f32* pY)
{
    f32 total = 0;
    for (s32 i = 0; i < PortSaves::kNumCities; i++)
    {
        pWidths[i] = TextAt(Translate(kCities[i]), 0, 0, MenuFont(), true, false, false);
        total += pWidths[i];
    }
    const f32 gap = 36;
    f32 x = (view.mPanel[0] + view.mPanel[2]) / 2 - (total + gap * (PortSaves::kNumCities - 1)) / 2;
    for (s32 i = 0; i < PortSaves::kNumCities; i++)
    {
        pX[i] = x;
        x += pWidths[i] + gap;
    }
    *pY = view.mPanel[1] + 10;
}

// The page's layout. The text's size must be the body's (TextScaleScope) for the widths it measures.
void ModernLayout(Layout* pLayout, ModernView* pView)
{
    ModernNormalize();
    if (sKeyNames.empty() || sKeyNamesGeneration != PortLanguages::Generation())
    {
        LoadKeyNames();
    }
    Layout& layout = *pLayout;
    ModernView& view = *pView;
    view = ModernView();
    Item* pItems = layout.mItems;
    const s32 count = Items(sPage, pItems);
    const s16 normal = MenuFont();
    const bool controls = sPage == kKeyBindingsPage;
    const bool saves = sPage == kSavesPage;
    const bool options = IsOptionsPage(sPage);
    const bool unavailable = count == 1 && pItems[0].mKind == kUnavailable;
    const bool content = sPage == kMapPage || sPage == kStatsPage || sPage == kTranscriptPage || sPage == kPlayersPage;
    const s32 columns = controls ? kColumns : (saves ? kSaveColumns : 1);

    view.mTabs = sPauseTabsActive;
    view.mTop = view.mTabs ? PortMenuShell::kContentTopTabs : PortMenuShell::kContentTop;
    view.mBottom = PortMenuShell::kContentBottom;
    view.mOptions = options;
    view.mRows = !unavailable && !content;
    view.mCentred = !options && !saves;

    // The categories' column, as wide as its longest name.
    f32 left = PortMenuShell::Left();
    if (options)
    {
        view.mNumCats = ModernCategories(view.mCats, view.mCatGaps);
        f32 widest = 0;
        f32 y = view.mTop + 8;
        for (s32 i = 0; i < view.mNumCats; i++)
        {
            widest = Max(widest, TextAt(CategoryName(view.mCats[i]), 0, 0, normal, true, false, false));
            y += view.mCatGaps[i] ? kModernGap : 0;
            view.mCatY[i] = y;
            y += ModernRow();
        }
        view.mSideRight = PortMenuShell::Left() + Max(150.0f, widest + 26);
        left = view.mSideRight + 8;
    }

    // The widths: the names', each column's values'. KEYBINDINGS' at the size that fits its columns in the panel.
    const f32 bodyScale = sTextScale;
    if (controls)
    {
        sTextScale = bodyScale * sKeysFit;
    }
    f32 nameWidth = 0;
    f32 widths[kNumColumns] = {};
    wchar_t texts[kMaxTexts][kTextLength];
    for (s32 c = 0; c < columns && controls; c++)
    {
        widths[c] = Width(Translate(kColumnNames[c]), normal);
    }
    for (s32 c = 0; c < columns && saves; c++)
    {
        widths[c] = Width(Translate(kSaveHeadings[c]), normal);
    }
    for (s32 i = 0; i < sNumSaves && saves; i++)
    {
        ItemValues(Item{kSave, i, false}, texts);
        for (s32 c = 0; c < columns; c++)
        {
            widths[c] = Max(widths[c], Width(texts[c], normal));
        }
    }
    const f32 panelLeft = options || saves || content ? left : kModernListLeft;
    const f32 panelRight = options || saves || content ? PortMenuShell::Right() : kModernListRight;
    if (saves)
    {
        // What the columns leave of the panel, a job's title cut to fit (ItemName).
        sSaveNameWidth = panelRight - panelLeft - 30 - widths[0] - widths[1] - widths[2] - 20 * columns;
    }
    for (s32 i = 0; i < count; i++)
    {
        const Item& item = pItems[i];
        nameWidth = Max(nameWidth, TextAt(ItemName(item), 0, 0, normal, true, false, false));
        if (item.mKind == kSetting || item.mKind == kBinding || item.mKind == kRadio || item.mKind == kSaveSlot ||
            item.mKind == kPadView)
        {
            ItemValues(item, texts);
            for (s32 c = 0; c < columns; c++)
            {
                widths[c] = Max(widths[c], (c ? 0 : ModernTextOffset(item)) + Width(texts[c], normal));
            }
        }
    }

    sTextScale = bodyScale;

    // The columns: a setting's value in the same place on every options page, further right only for longer names;
    // the bindings' three after the names; the saves' on the panel's right.
    const f32 nameX = panelLeft + (view.mCentred ? 18.0f : 14.0f);
    const f32 rowRight = panelRight - 6;
    layout.mCount = count;
    layout.mControls = controls;
    layout.mColumns = columns;
    layout.mX = nameX;
    layout.mCentredRows = false;
    layout.mOffsetY = 0;
    layout.mBlockRight = rowRight;
    layout.mPanelLeft = panelLeft;
    layout.mPanelRight = panelRight;
    if (saves)
    {
        f32 x = rowRight - 10;
        for (s32 c = columns - 1; c >= 0; c--)
        {
            x -= widths[c];
            layout.mColumnX[c] = x;
            x -= 20;
        }
    }
    else if (controls)
    {
        for (f32 gap = 18; gap >= 6; gap -= 4)
        {
            layout.mColumnX[0] = nameX + nameWidth + gap + 4;
            for (s32 c = 1; c < columns; c++)
            {
                layout.mColumnX[c] = layout.mColumnX[c - 1] + widths[c - 1] + gap;
            }
            if (layout.mColumnX[columns - 1] + widths[columns - 1] <= rowRight - 8)
            {
                break;
            }
        }
        // The columns at their closest: the text's size they fit at, for the next layout (the mouse's, before the
        // page is drawn).
        const f32 fixed = 4 + 6.0f * columns;
        const f32 span = layout.mColumnX[columns - 1] + widths[columns - 1] - nameX - fixed;
        const f32 room = rowRight - 8 - nameX - fixed;
        if (span > 0)
        {
            const f32 fit = room / (span / sKeysFit);
            sKeysFit = fit >= 1.0f ? 1.0f : Max(0.6f, static_cast<f32>(static_cast<s32>(fit * 50)) / 50);
        }
    }
    else
    {
        const f32 fixed = options ? panelLeft + (panelRight - panelLeft) * 0.58f : 0.0f;
        f32 x = Max(fixed, nameX + nameWidth + (view.mCentred ? 30.0f : 16.0f));
        if (x + widths[0] > rowRight - 16)
        {
            x = Max(nameX + nameWidth + 14, rowRight - 16 - widths[0]);
        }
        layout.mColumnX[0] = x;
    }

    // The rows, from the top of their window: closer together before the page scrolls.
    f32 rel[kMaxItems];
    f32 total = 0;
    for (f32 step = (options || saves || content) ? ModernRow() : ModernListRow();; step--)
    {
        layout.mLineStep = step;
        f32 y = 0;
        for (s32 i = 0; i < count; i++)
        {
            if (pItems[i].mTitle)
            {
                y += (i ? kModernTitleGap : 0) + kModernTitle;
            }
            else if (pItems[i].mGap && i)
            {
                y += kModernGap;
            }
            rel[i] = y;
            y += Height(pItems[i], step);
        }
        total = y;
        // The window is known only for the options and the saves; a list's panel grows with its rows.
        const f32 window = view.mBottom - view.mTop - (options ? 8 + 6 + 2 * kModernHelpStep + 12 + (controls ? ModernRow() + 4 : 0)
                                                               : (saves ? 60.0f : 80.0f));
        if (total <= window || step <= ModernMinRow())
        {
            break;
        }
    }
    view.mTotal = total;

    wchar_t question[kTextLength + 48];
    const f32 questionHeight = ModernQuestion(question, GTA2_COUNTOF(question))
                                   ? ModernLines(question, 0, 0, panelRight - panelLeft - 36, true, false, false) * kModernHelpStep + 10
                                   : 0.0f;
    if (options || saves || content)
    {
        view.mPanel[0] = panelLeft;
        view.mPanel[1] = view.mTop;
        view.mPanel[2] = panelRight;
        view.mPanel[3] = view.mBottom;
        view.mPanelDrawn = sPage != kMapPage && sPage != kPlayersPage;
        view.mRowsTop = view.mTop + 8;
        view.mRowsBottom = view.mBottom - 8;
        if (options)
        {
            view.mHelpY = view.mBottom - 8 - 2 * kModernHelpStep;
            view.mRowsBottom = view.mHelpY - 12;
            if (controls)
            {
                view.mHeadY = view.mRowsTop;
                view.mRowsTop += ModernRow() + 4;
            }
        }
        if (saves)
        {
            // The cities, then the columns' headings, then the saves.
            view.mHeadY = view.mTop + 34;
            view.mRowsTop = view.mTop + 54;
        }
    }
    else if (view.mRows)
    {
        // A list or a question: the panel around its rows, in the middle of the page, with room for two lines of help.
        const f32 height = 14 + questionHeight + total + 12 + 2 * kModernHelpStep + 10;
        const f32 top = Max(view.mTop, (view.mTop + view.mBottom - height) / 2);
        view.mPanel[0] = panelLeft;
        view.mPanel[1] = top;
        view.mPanel[2] = panelRight;
        view.mPanel[3] = top + height < view.mBottom ? top + height : view.mBottom;
        view.mPanelDrawn = true;
        view.mQuestionY = questionHeight > 0 ? top + 14 : 0.0f;
        view.mRowsTop = top + 14 + questionHeight;
        view.mHelpY = view.mPanel[3] - 10 - 2 * kModernHelpStep;
        view.mRowsBottom = view.mHelpY - 8;
    }
    view.mRowLeft = view.mPanel[0] + 4;
    view.mRowRight = view.mPanel[2] - 4;

    // The scroll: as it was, moved only as far as the selected row needs to be seen whole (with its group's title).
    f32& scroll = sModernScroll[sPage];
    const f32 window = view.mRowsBottom - view.mRowsTop;
    if (total <= window || !view.mRows)
    {
        scroll = 0;
    }
    else
    {
        const s32 selected = sSelected[sPage] >= 0 && sSelected[sPage] < count ? sSelected[sPage] : 0;
        const f32 above = pItems[selected].mTitle ? kModernTitle : 0.0f;
        const f32 rowTop = selected ? rel[selected] - above : 0.0f;
        const f32 rowBottom = rel[selected] + Height(pItems[selected], layout.mLineStep);
        scroll = scroll > rowTop ? rowTop : scroll;
        scroll = scroll < rowBottom - window ? rowBottom - window : scroll;
        scroll = scroll > total - window ? total - window : (scroll < 0 ? 0 : scroll);
        view.mRowRight -= 7; // the scroll bar's
    }
    view.mScroll = scroll;
    for (s32 i = 0; i < count; i++)
    {
        layout.mY[i] = view.mRowsTop + rel[i] - scroll;
    }
    layout.mUnderPage = view.mHelpY;
    layout.mBottom = view.mPanel[3];
}

// Where a row's value starts and its text scale over the page's. The values' column stands after the page's longest
// name; a value too long for what is left of the panel there starts further left, after its own row's name, and is drawn
// smaller only if that is not enough (Brazilian Portuguese's LANGUAGE ended past the frame).
f32 ModernValueX(const Layout& layout, const Item& item, const wchar_t* pValue, f32* pScale)
{
    *pScale = 1.0f;
    const f32 columnX = layout.mColumnX[0];
    Slider slider;
    if (layout.mControls || item.mKind == kSave || GetSlider(item, &slider))
    {
        return columnX;
    }
    const f32 width = Width(pValue, MenuFont());
    const f32 right = layout.mBlockRight - 16; // the arrow after the value
    if (width <= 0 || columnX + ModernTextOffset(item) + width <= right)
    {
        return columnX;
    }
    const f32 nearest = layout.mX + TextAt(ItemName(item), 0, 0, MenuFont(), true, false, false) + 24;
    const f32 x = Max(nearest < columnX ? nearest : columnX, right - width - ModernTextOffset(item));
    const f32 room = right - x - ModernTextOffset(item);
    if (room < width)
    {
        *pScale = Max(0.5f, room / width);
    }
    return x;
}

// The row under a canvas point, -1 if none.
s32 ModernLineAt(const Layout& layout, const ModernView& view, f32 x, f32 y)
{
    if (!view.mRows || x < view.mRowLeft || x >= view.mRowRight)
    {
        return -1;
    }
    for (s32 i = 0; i < layout.mCount; i++)
    {
        if (ModernRowVisible(layout, view, i) && y >= layout.mY[i] && y < layout.mY[i] + Height(layout.mItems[i], layout.mLineStep))
        {
            return i;
        }
    }
    return -1;
}

// The tab row: where each tab's label starts (by position in the row) and its width. Returns the labels' text scale:
// 1, or less in a language whose names are too long for the row (Russian: the last tab ended past the frame).
f32 ModernTabsLayout(f32* pX, f32* pWidths)
{
    TextScaleScope tabs(1.0f);
    f32 total = 0;
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        const wchar_t* pLabel = Translate(kModernTabNames[kModernTabs[i]]);
        pWidths[i] = Max(TextAt(pLabel, 0, 0, MenuFont(), false, false, false), TextAt(pLabel, 0, 0, MenuFont(), true, false, false));
        total += pWidths[i];
    }
    const f32 kTightGap = 10.0f;
    const f32 most = PortMenuShell::Right() - PortMenuShell::Left() - 16 - kTightGap * (kNumPauseTabs - 1);
    const f32 scale = total > most ? most / total : 1.0f;
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        pWidths[i] *= scale;
    }
    const f32 room = PortMenuShell::Right() - PortMenuShell::Left() - total * scale - 16;
    const f32 gap = room / (kNumPauseTabs - 1) < kModernTabGap ? room / (kNumPauseTabs - 1) : kModernTabGap;
    f32 x = PortMenuShell::Left() + 8;
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        pX[i] = x;
        x += pWidths[i] + gap;
    }
    return scale;
}

// The tab under a canvas point (a PauseTab), -1 if none.
s32 ModernTabAt(f32 x, f32 y)
{
    if (y < PortMenuShell::kTabsY - 5 || y >= PortMenuShell::kTabsRuleY + 3)
    {
        return -1;
    }
    f32 tabX[kNumPauseTabs];
    f32 widths[kNumPauseTabs];
    ModernTabsLayout(tabX, widths);
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        const f32 half = i + 1 < kNumPauseTabs ? (tabX[i + 1] - tabX[i] - widths[i]) / 2 : 10.0f;
        if (x >= tabX[i] - (i ? half : 10.0f) && x < tabX[i] + widths[i] + half)
        {
            return kModernTabs[i];
        }
    }
    return -1;
}

void ModernDrawTabs()
{
    f32 tabX[kNumPauseTabs];
    f32 widths[kNumPauseTabs];
    const f32 textScale = ModernTabsLayout(tabX, widths);
    TextScaleScope tabs(textScale);
    const f32 textY = PortMenuShell::kTabsY + (1.0f - textScale) * 8.0f; // smaller letters stay in the row's middle
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        const bool selected = kModernTabs[i] == sPauseTab;
        const wchar_t* pLabel = Translate(kModernTabNames[kModernTabs[i]]);
        if (selected)
        {
            // The row with the input shows it: a bar behind its tab; the tab of the page shown keeps its underline.
            if (sPauseTabBar)
            {
                PortMenuShell::Fill(tabX[i] - 8, PortMenuShell::kTabsY - 4, tabX[i] + widths[i] + 8, PortMenuShell::kTabsRuleY, PortMenuShell::kLine,
                                    0.10f);
            }
            PortMenuShell::Fill(tabX[i] - 8, PortMenuShell::kTabsRuleY - 1.5f, tabX[i] + widths[i] + 8, PortMenuShell::kTabsRuleY + 1.0f,
                                PortMenuShell::kRed);
        }
        else if (kModernTabs[i] == sPauseTabHover)
        {
            // Under the pointer: a fainter bar, as nothing opens before the click (turn 1127).
            PortMenuShell::Fill(tabX[i] - 8, PortMenuShell::kTabsY - 4, tabX[i] + widths[i] + 8, PortMenuShell::kTabsRuleY, PortMenuShell::kLine,
                                0.06f);
        }
        const f32 width = TextAt(pLabel, 0, 0, MenuFont(), selected, false, false);
        Text(pLabel, tabX[i] + (widths[i] - width) / 2, textY, MenuFont(), selected);
    }
}

// The header's title, the tab row and the footer with its hints, over a page already drawn.
void ModernChrome()
{
    const wchar_t* pTitle = Title();
    // A tab's own list (GAME's actions, LOAD without saves) is named as its tab.
    if (sPauseTabsActive && sPage == kMainPage)
    {
        pTitle = Translate(sPauseTab == kLoadTab ? L"LOAD GAME" : kModernTabNames[sPauseTab]);
    }
    PortMenuShell::Header(true, false);
    DrawPageTitle(pTitle, sLeft + PortMenuShell::Left() * sScale, sTop + PortMenuShell::kTitleY * sScale, sScale);
    if (sPauseTabsActive)
    {
        PortMenuShell::TabsRule();
        ModernDrawTabs();
    }
    PortMenuShell::FooterRule();
    DrawPauseHints(sScale, sLeft, sTop);
}

// A setting's level meter, as the classic menu's at the body's size.
void ModernSlider(const Slider& slider, f32 x, f32 y, bool selected, bool dim)
{
    const s32 segments = 20;
    const f32 top = y + 4;
    const f32 bottom = y + 10;
    const f32 pitch = kModernSlider / segments;
    const f32 fill = slider.mMax > slider.mMin ? static_cast<f32>(slider.mValue - slider.mMin) / static_cast<f32>(slider.mMax - slider.mMin) : 0.0f;
    const f32 level = dim ? 0.4f : (selected ? 1.0f : 0.6f);
    for (s32 i = 0; i < segments; i++)
    {
        const f32 left = x + i * pitch;
        s32 colour = 0x2A2A2A;
        if (static_cast<f32>(i) + 0.5f <= fill * segments)
        {
            const f32 t = static_cast<f32>(i) / (segments - 1);
            colour = (static_cast<s32>(255.0f * t * level) << 16) | (static_cast<s32>(255.0f * (1.0f - t) * level) << 8);
        }
        Rect(left, top, left + pitch - 1, bottom, colour);
    }
}

// A group's title: the frontend's small red and white font with a dark red rule up to right.
void ModernTitle(const wchar_t* pTitle, f32 x, f32 y, f32 right)
{
    const f32 size = 4.0f / 3 * kBodyScale;
    wchar_t text[kTextLength];
    wcsncpy(text, pTitle, kTextLength - 1);
    text[kTextLength - 1] = 0;
    DrawString(text, Fx(sLeft + x * sScale), Fx(sTop + y * sScale), gFrontendFont6, Fx(sScale * size), palette_types_enum::sprites_2, 0, 0,
               0);
    const f32 width = Frontend::GetMaxTextWidth(text, gFrontendFont6) * size;
    PortMenuShell::Fill(x + width + 6, y + 7, right, y + 8, PortMenuShell::kDarkRed);
}

// What a greyed setting needs, in the player's language (menu.cpp's DrawRequirement, as a text).
void ModernRequirement(const Item& item, wchar_t* pOut, size_t size)
{
    const PortSettings::Id id = static_cast<PortSettings::Id>(item.mArg);
    if (OffInNetworkGame(item))
    {
        PortSettings::Format(pOut, size, L"%ls", Translate(L"NOT IN NETWORK GAMES"));
        return;
    }
    if (id == PortSettings::kMouseAim && PortSettings::Hybrid())
    {
        PortSettings::Format(pOut, size, L"%ls", Translate(L"AUTOMATIC IN HYBRID"));
        return;
    }
    const PortSettings::Id requirement = PortSettings::Requirement(id);
    const wchar_t* pName = requirement == PortSettings::kLighting
                               ? L"DAY-NIGHT CYCLE"
                               : (requirement == PortSettings::kControls ? (id == PortSettings::kMouseAim ? L"CLASSIC" : L"TWIN STICK")
                                                                         : PortSettings::Name(requirement));
    PortSettings::Format(pOut, size, Translate(L"NEEDS %ls"), Translate(pName));
}

void ModernDraw(f32 scale, f32 left, f32 top)
{
    sRoom = Max(0, left / scale - 10);
    sScale = scale;
    sLeft = left;
    sTop = top;
    {
        TextScaleScope body(kBodyScale);
        Layout layout;
        ModernView view;
        ModernLayout(&layout, &view);
        const s16 normal = MenuFont();
        const bool pageFocus = !(sPauseTabsActive && sPauseTabBar);
        // reG2-3D (turn 1012): the letters, not the font's line, in the row's middle (kFrontInk, menu_front.inl)
        const f32 textY = (layout.mLineStep - 16.0f * kBodyScale) / 2 - 16.0f * kBodyScale * kModernInk;

        // The categories.
        if (view.mOptions)
        {
            PortMenuShell::Panel(PortMenuShell::Left(), view.mTop, view.mSideRight, view.mBottom);
            for (s32 i = 0; i < view.mNumCats; i++)
            {
                const bool current = view.mCats[i] == sPage;
                if (current)
                {
                    PortMenuShell::SelectedRow(PortMenuShell::Left() + 4, view.mCatY[i], view.mSideRight - 4, view.mCatY[i] + ModernRow(),
                                               pageFocus && sSideFocus);
                }
                Text(CategoryName(view.mCats[i]), PortMenuShell::Left() + 14, view.mCatY[i] + (ModernRow() - 16.0f * kBodyScale) / 2, normal,
                     current);
            }
        }
        if (view.mPanelDrawn)
        {
            PortMenuShell::Panel(view.mPanel[0], view.mPanel[1], view.mPanel[2], view.mPanel[3]);
        }

        // What stands over the rows: the bindings' columns, the saves' cities and headings, a question.
        // KEYBINDINGS' headings and rows at the size its columns fit at (ModernLayout).
        const f32 bodyScale = sTextScale;
        if (layout.mControls)
        {
            sTextScale = bodyScale * sKeysFit;
        }
        for (s32 c = 0; c < layout.mColumns && layout.mControls; c++)
        {
            Text(Translate(kColumnNames[c]), layout.mColumnX[c], view.mHeadY + textY, normal, false, true);
        }
        if (sPage == kSavesPage)
        {
            f32 tabX[PortSaves::kNumCities];
            f32 widths[PortSaves::kNumCities];
            f32 tabY;
            ModernCityTabs(view, tabX, widths, &tabY);
            const f32 before = tabX[0] - 22;
            const f32 after = tabX[PortSaves::kNumCities - 1] + widths[PortSaves::kNumCities - 1] + 22;
            if (PadMode())
            {
                GlyphAt(PortPrompts::kPadLeftShoulder, before - GlyphAt(PortPrompts::kPadLeftShoulder, 0, 0, false) / 2, tabY - 3, true);
                GlyphAt(PortPrompts::kPadRightShoulder, after - GlyphAt(PortPrompts::kPadRightShoulder, 0, 0, false) / 2, tabY - 3, true);
            }
            else
            {
                PortMenuShell::Arrow(before, tabY + 6, 8.0f, true, PortMenuShell::kRed);
                PortMenuShell::Arrow(after, tabY + 6, 8.0f, false, PortMenuShell::kRed);
            }
            for (s32 i = 0; i < PortSaves::kNumCities; i++)
            {
                const bool current = i == sTab;
                const f32 width = TextAt(Translate(kCities[i]), 0, 0, normal, current, false, false);
                Text(Translate(kCities[i]), tabX[i] + (widths[i] - width) / 2, tabY, normal, current || (i == sTabHover && sTabEnabled[i]),
                     !sTabEnabled[i]);
                if (current)
                {
                    PortMenuShell::Fill(tabX[i] - 4, tabY + 15, tabX[i] + widths[i] + 4, tabY + 17, PortMenuShell::kRed);
                }
            }
            PortMenuShell::Fill(view.mPanel[0] + 10, view.mTop + 30, view.mPanel[2] - 10, view.mTop + 31, PortMenuShell::kLine, 0.10f);
            if (layout.mCount > 0)
            {
                for (s32 c = 0; c < kSaveColumns; c++)
                {
                    Text(Translate(kSaveHeadings[c]), layout.mColumnX[c], view.mHeadY + textY, normal, false, true);
                }
            }
            else
            {
                const wchar_t* pNoSave = Translate(L"NO SAVE");
                Text(pNoSave, (view.mPanel[0] + view.mPanel[2] - Width(pNoSave, normal)) / 2, (view.mRowsTop + view.mRowsBottom) / 2 - 8,
                     normal, false, true);
            }
        }
        wchar_t question[kTextLength + 48];
        if (view.mQuestionY > 0 && ModernQuestion(question, GTA2_COUNTOF(question)))
        {
            ModernLines(question, view.mPanel[0] + 18, view.mQuestionY, view.mPanel[2] - view.mPanel[0] - 36, true, false, true);
        }
        if (sPage == kTranscriptPage && !sTranscript)
        {
            const wchar_t* pEmpty = Translate(L"NO MESSAGES YET");
            Text(pEmpty, 320 - Width(pEmpty, normal) / 2, (view.mTop + view.mBottom) / 2 - 8, normal, false, true);
        }
        if (!view.mRows && layout.mCount == 1 && layout.mItems[0].mKind == kUnavailable)
        {
            const wchar_t* pNone = ItemName(layout.mItems[0]);
            Text(pNone, 320 - Width(pNone, normal) / 2, (view.mTop + view.mBottom) / 2 - 8, normal, false, true);
        }

        // The rows.
        wchar_t texts[kMaxTexts][kTextLength];
        const bool rowFocus = pageFocus && !(view.mOptions && sSideFocus);
        for (s32 i = 0; i < layout.mCount && view.mRows; i++)
        {
            const Item& item = layout.mItems[i];
            if (!ModernRowVisible(layout, view, i))
            {
                continue;
            }
            const f32 y = layout.mY[i];
            const f32 rowHeight = Height(item, layout.mLineStep);
            const bool selected = rowFocus && i == sSelected[sPage];
            const bool dim = !IsEnabled(item);
            ItemValues(item, texts);
            if (item.mTitle && y - kModernTitle >= view.mRowsTop - 0.5f)
            {
                ModernTitle(Translate(item.mTitle), layout.mX, y - kModernTitle, view.mRowRight - 8);
            }
            if (selected)
            {
                PortMenuShell::SelectedRow(view.mRowLeft, y, view.mRowRight, y + rowHeight, true);
            }
            if (item.mKind == kBinding && sCapturing == item.mArg)
            {
                DrawCaptureScan(view.mRowLeft, y, view.mRowRight, y + rowHeight);
            }
            if (item.mKind == kRetry)
            {
                const s32 rows = RetryRows(texts);
                for (s32 r = 0; r < rows; r++)
                {
                    Text(texts[r], layout.mX, y + r * layout.mLineStep + textY, normal, selected, r == rows - 1 && !selected);
                }
                continue;
            }
            Text(ItemName(item), layout.mX, y + textY, normal, selected, dim);
            f32 valueScale;
            const f32 valueLeft = ModernValueX(layout, item, texts[0], &valueScale);
            const f32 valueX = valueLeft + ModernTextOffset(item);
            Slider slider;
            if (GetSlider(item, &slider))
            {
                ModernSlider(slider, layout.mColumnX[0], y + (layout.mLineStep - 14) / 2, selected, dim);
            }
            {
                TextScaleScope fit(sTextScale * valueScale);
                Text(texts[0], valueX, y + textY + (1.0f - valueScale) * 5.0f, normal, selected, dim);
            }
            for (s32 c = 1; c < layout.mColumns && (item.mKind == kBinding || item.mKind == kSave); c++)
            {
                // A pad button's picture, as printed on the pad used last; the directions in words.
                const s32 code = item.mKind == kBinding && c == kPadColumn && sCapturing != item.mArg ? GetBinding(c, item.mArg) : -1;
                if (code >= 0 && code < 12 && PortPrompts::Available())
                {
                    GlyphAt(static_cast<PortPrompts::Glyph>(code), layout.mColumnX[c], y + layout.mLineStep / 2 - kTextMiddle, true, selected,
                            kListGlyphHeight * kBodyScale);
                }
                else
                {
                    Text(texts[c], layout.mColumnX[c], y + textY, normal, selected);
                }
            }
            if (selected && item.mKind == kBinding && layout.mColumns > 1)
            {
                PortMenuShell::Arrow(layout.mColumnX[sColumn] - 9, y + layout.mLineStep / 2, 8.0f, false, PortMenuShell::kRed);
            }
            // The arrows a value is changed with, beside it on the selected row (the shell's triangles: the game's
            // arrow sprites carry a black box, which shows on the bar).
            if (selected && !dim && (item.mKind == kSetting || item.mKind == kRadio || item.mKind == kSaveSlot || item.mKind == kPadView))
            {
                PortMenuShell::Arrow(valueLeft - 9, y + layout.mLineStep / 2, 8.0f, true, PortMenuShell::kRed);
                PortMenuShell::Arrow(valueX + Width(texts[0], normal) * valueScale + 9, y + layout.mLineStep / 2, 8.0f, false, PortMenuShell::kRed);
            }
        }
        sTextScale = bodyScale;
        if (view.mRows && view.mTotal > view.mRowsBottom - view.mRowsTop)
        {
            const f32 window = view.mRowsBottom - view.mRowsTop;
            PortMenuShell::ScrollBar(view.mPanel[2] - 8, view.mRowsTop, view.mRowsBottom, view.mScroll / view.mTotal, window / view.mTotal);
        }

        // GAMEPAD LAYOUT's pad picture and its labels between the rows and the help, at the panel's width.
        if (sPage == kPadLayoutPage && layout.mCount > 0)
        {
            const f32 areaTop = layout.mY[layout.mCount - 1] + layout.mLineStep + 6;
            const f32 areaBottom = view.mHelpY - 12;
            const f32 fit = (view.mPanel[2] - view.mPanel[0] - 8) / 640.0f;
            const f32 padScale = scale * fit;
            const f32 padLeft = left + (view.mPanel[0] + view.mPanel[2]) / 2 * scale - 320.0f * padScale;
            PortPadLayout::Draw(padScale, padLeft, top, areaTop / fit, areaBottom / fit);
        }

        // The help strip: the selected row's help, or what it needs while it is greyed.
        if (view.mHelpY > 0 && view.mRows)
        {
            if (view.mOptions)
            {
                PortMenuShell::Fill(view.mPanel[0] + 10, view.mHelpY - 6, view.mPanel[2] - 10, view.mHelpY - 5, PortMenuShell::kLine, 0.10f);
            }
            const s32 selected = sSelected[sPage];
            if (rowFocus && selected >= 0 && selected < layout.mCount)
            {
                const Item& item = layout.mItems[selected];
                const bool dim = !IsEnabled(item);
                wchar_t requirement[96];
                const wchar_t* pHelp = item.mKind == kSetting ? PortSettings::Help(static_cast<PortSettings::Id>(item.mArg)) : NULL;
                pHelp = item.mKind == kSaveSlot
                            ? PortSaveAny::BlockedReason()
                            : (item.mKind == kSaveAndQuit
                                   ? sQuitBlocked
                                   : (item.mKind == kQuit && item.mArg && !sNetwork ? L"PROGRESS SINCE YOUR LAST SAVE WILL BE LOST" : pHelp));
                pHelp = pHelp ? Translate(pHelp) : NULL;
                if (dim && item.mKind == kSetting)
                {
                    ModernRequirement(item, requirement, GTA2_COUNTOF(requirement));
                    pHelp = requirement;
                }
                if (pHelp)
                {
                    ModernLines(pHelp, view.mPanel[0] + 14, view.mHelpY, view.mPanel[2] - view.mPanel[0] - 28, view.mCentred, true, true);
                }
            }
        }
    }
    ModernChrome();
}

// A slider's value under the mouse (menu.cpp's SetSliderAt at the body's size).
Result ModernSetSliderAt(const Item& item, f32 x, f32 trackX)
{
    Slider slider;
    if (!GetSlider(item, &slider))
    {
        return kNothing;
    }
    const f32 steps = (x - trackX) * (slider.mMax - slider.mMin) / kModernSlider;
    s32 value = slider.mMin + static_cast<s32>(steps < 0 ? steps - 0.5f : steps + 0.5f);
    value = value < slider.mMin ? slider.mMin : (value > slider.mMax ? slider.mMax : value);
    if (value == slider.mValue)
    {
        return kNothing;
    }
    PortSettings::Change(static_cast<PortSettings::Id>(item.mArg), value - slider.mValue);
    return value < slider.mValue ? kLowered : kRaised;
}

#if defined(GTA2_PORT_SDL)
Result ModernMouse(f32 scale, f32 left, f32 top)
{
    float frameX;
    float frameY;
    int leftClicks;
    int rightClicks;
    int wheel;
    const bool moved = port_TakeMouse(&frameX, &frameY, &leftClicks, &rightClicks, &wheel);
    sRoom = Max(0, left / scale - 10);
    if (sCapturing >= 0)
    {
        // The right button cancels, but binds as a second key.
        if (rightClicks && sColumn != kAltColumn)
        {
            sCapturing = -1;
            return kWentBack;
        }
        return kNothing;
    }
    if (rightClicks)
    {
        sDragging = false;
        return Back();
    }
    const f32 x = (frameX - left) / scale;
    const f32 y = (frameY - top) / scale;
    if (sPauseTabsActive)
    {
        const s32 hitTab = ModernTabAt(x, y);
        sPauseTabHover = moved ? hitTab : sPauseTabHover;
        if (hitTab >= 0)
        {
            // Pointing lights a tab (ModernDrawTabs); a click opens it (turn 1127).
            return leftClicks ? ClickTab(hitTab) : kNothing;
        }
    }
    TextScaleScope body(kBodyScale);
    Layout layout;
    ModernView view;
    ModernLayout(&layout, &view);
    // A category: a click shows it, with the input on the column.
    if (view.mOptions && x >= PortMenuShell::Left() && x < view.mSideRight)
    {
        for (s32 i = 0; i < view.mNumCats && leftClicks; i++)
        {
            if (y >= view.mCatY[i] && y < view.mCatY[i] + ModernRow())
            {
                sDragging = false;
                sPauseTabBar = false;
                sSideFocus = true;
                if (view.mCats[i] == sPage)
                {
                    return kNothing;
                }
                sPage = view.mCats[i];
                sOptionsPage = sPage;
                return kEntered;
            }
        }
        return kNothing;
    }
    if (sPage == kSavesPage)
    {
        f32 tabX[PortSaves::kNumCities];
        f32 widths[PortSaves::kNumCities];
        f32 tabY;
        ModernCityTabs(view, tabX, widths, &tabY);
        s32 tab = -1;
        if (y >= tabY - 5 && y < tabY + 20)
        {
            const f32 right = tabX[PortSaves::kNumCities - 1] + widths[PortSaves::kNumCities - 1];
            tab = x >= tabX[0] - 34 && x < tabX[0] - 10 ? PortSaves::kNumCities : (x >= right + 10 && x < right + 34 ? PortSaves::kNumCities + 1 : -1);
            for (s32 i = 0; i < PortSaves::kNumCities && tab < 0; i++)
            {
                tab = x >= tabX[i] - 10 && x < tabX[i] + widths[i] + 10 ? i : -1;
            }
        }
        sTabHover = moved ? (tab < PortSaves::kNumCities ? tab : -1) : sTabHover;
        if (tab >= 0 && leftClicks)
        {
            const s32 step = tab == PortSaves::kNumCities ? -1 : 1;
            return tab < PortSaves::kNumCities ? ChangeTab(tab, 0) : ChangeTab(sTab + step, step);
        }
    }
    s32& selected = sSelected[sPage];
    sDragging = sDragging && port_MouseLeftDown();
    if (sDragging && selected >= 0 && selected < layout.mCount)
    {
        return ModernSetSliderAt(layout.mItems[selected], x, layout.mColumnX[0]);
    }
    // The wheel moves along the rows (and scrolls a long page with them), over the page's panel.
    if (wheel && view.mRows && layout.mCount > 0 && x >= view.mPanel[0] && x < view.mPanel[2] && y >= view.mPanel[1] && y < view.mPanel[3])
    {
        // reG2-3D (turn 1057): a finger's drag (the touch controls send it as the wheel) moves the page itself, a row a
        // notch, and the selection only as far as it has to, to stay on the page: ModernLayout keeps the selected row
        // in view.
        if (TouchHints())
        {
            const f32 window = view.mRowsBottom - view.mRowsTop;
            if (view.mTotal <= window)
            {
                return kNothing;
            }
            f32 scroll = sModernScroll[sPage] - static_cast<f32>(wheel) * layout.mLineStep;
            scroll = scroll > view.mTotal - window ? view.mTotal - window : (scroll < 0 ? 0 : scroll);
            // The rows wholly on the page at that scroll (a group's first with its title): the selection goes to the
            // nearest of them.
            s32 first = -1, last = -1;
            for (s32 i = 0; i < layout.mCount; i++)
            {
                const f32 rowTop = layout.mY[i] - view.mRowsTop + view.mScroll - (i && layout.mItems[i].mTitle ? kModernTitle : 0.0f);
                const f32 rowBottom = layout.mY[i] - view.mRowsTop + view.mScroll + Height(layout.mItems[i], layout.mLineStep);
                if ((i ? rowTop : 0.0f) >= scroll - 0.5f && rowBottom <= scroll + window + 0.5f)
                {
                    first = first < 0 ? i : first;
                    last = i;
                }
            }
            if (first < 0)
            {
                return kNothing;
            }
            selected = selected < first ? first : (selected > last ? last : selected);
            sModernScroll[sPage] = scroll;
            sSideFocus = false;
            sPauseTabBar = false;
            return kNothing;
        }
        const s32 next = selected + (wheel < 0 ? 1 : -1);
        if (next < 0 || next >= layout.mCount)
        {
            return kNothing;
        }
        selected = next;
        sSideFocus = false;
        sPauseTabBar = false;
        return wheel < 0 ? kMovedDown : kMovedUp;
    }
    const s32 line = ModernLineAt(layout, view, x, y);
    if (line < 0)
    {
        return kNothing;
    }
    const Item& item = layout.mItems[line];
    // Pointing moves the selection silently; the input stays where it is until a click.
    if (moved || leftClicks)
    {
        selected = line;
        for (s32 c = 0; c < layout.mColumns && item.mKind == kBinding; c++)
        {
            sColumn = x >= layout.mColumnX[c] - 14 ? c : sColumn;
        }
        if (view.mOptions && sSideFocus && !(sPauseTabsActive && sPauseTabBar))
        {
            sSideFocus = false;
        }
    }
    if (!leftClicks)
    {
        return kNothing;
    }
    sSideFocus = false;
    sPauseTabBar = false;
    if (!IsEnabled(item))
    {
        return kNothing;
    }
    Slider slider;
    if (GetSlider(item, &slider) && x >= layout.mColumnX[0] - 4 && x < layout.mColumnX[0] + kModernSlider + 4)
    {
        sDragging = true;
        return ModernSetSliderAt(item, x, layout.mColumnX[0]);
    }
    if (item.mKind == kSetting || item.mKind == kRadio || item.mKind == kSaveSlot)
    {
        // The left arrow lowers, the rest of the row raises; SAVE GAME's arrows pick the slot, the rest of it saves.
        wchar_t texts[kMaxTexts][kTextLength];
        ItemValues(item, texts);
        f32 valueScale;
        const f32 valueLeft = ModernValueX(layout, item, texts[0], &valueScale);
        const f32 valueX = valueLeft + ModernTextOffset(item);
        const bool lower = x >= valueLeft - 18 && x < valueLeft - 2;
        if (item.mKind == kSaveSlot)
        {
            const f32 rightX = valueX + Width(texts[0], MenuFont()) * valueScale;
            if (lower || (x >= rightX + 2 && x < rightX + 18))
            {
                PortSaveAny::CycleSlot(lower ? -1 : 1);
                return lower ? kLowered : kRaised;
            }
        }
        else if (item.mKind == kRadio)
        {
            return lower ? kPreviousStation : kNextStation;
        }
        else
        {
            PortSettings::Change(static_cast<PortSettings::Id>(item.mArg), lower ? -1 : 1);
            return lower ? kLowered : kRaised;
        }
    }
    if (item.mKind == kPadView)
    {
        PortPadLayout::ToggleView();
        return kRaised;
    }
    return HandleInput(kSelect);
}
#endif
