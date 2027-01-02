// reG2-3D (turn 1011): MENU STYLE NEW — the settings menu's pages laid out in the shell every menu shares
// (menu_shell.hpp). Included by menu.cpp inside PortMenu's unnamed namespace, after the classic layout it stands
// beside: the pages' items, values, settings and saves are menu.cpp's own, only where they go and how the input moves
// between them is new. MENU STYLE CLASSIC runs none of this.
//
// The pages:
//   - the options (turn 1165): seven categories in a column on the left; a category of more than one of the classic
//     menu's pages has them as a row of buttons in the panel's head (CONTROLS: GENERAL, AIMING, GAMEPAD, ...); under it
//     the page's settings, each with a button to step it either way, and the selected one's help at the panel's foot;
//   - the pause menu: its tabs in the header (MAP, BRIEF, STATS, OPTIONS, GAME; turn 1214: LOAD is a row of GAME), the tab's page under it;
//   - the saves: the cities as tabs in the panel's head, the saves in columns;
//   - a list of actions or a question (the GAME tab, LOAD GAME's warning, DELETE SAVE, QUIT GAME): a panel in the
//     middle of the page.
// Every page's rows are the same: the name on the left, the value in one column, the selected row under a bar; a page
// with more rows than its panel shows scrolls. The sizes follow what points at them (Sizes): a finger or the headset's
// ray needs higher rows and larger letters than the keys, the pad and a mouse.

// The menu font's letters stand this much of its line under the line's middle: taken off a row's text, they are in
// the middle of the row and of its selection bar.
const f32 kModernInk = 0.075f;
// The menu font's line at text scale 1.
const f32 kModernLine = 16.0f;
// The space before a group's title, and before a row set apart.
const f32 kModernTitleGap = 8.0f;
const f32 kModernGap = 7.0f;
// A list of actions' panel, half its width from the page's middle.
const f32 kModernListHalf = 240.0f;
const f32 kFingerListHalf = 330.0f;
// The tab row: from one label to the next.
const f32 kModernTabGap = 34.0f;

// reG2-3D (turn 1165): what the pages are measured with, in canvas units.
struct ModernSizes
{
    bool mPointed;  // a finger or the headset's ray
    f32 mText;      // the rows' text scale
    f32 mHelp;      // the help's
    f32 mTabs;      // the header's tabs'
    f32 mRow;       // a setting's row
    f32 mListRow;   // a row of a list of actions, and the closest it gets before the list scrolls
    f32 mListMin;
    f32 mSideRow;   // a category's
    f32 mTitle;     // a group's title, above its first row
    f32 mPart;      // the button of one of a category's pages
    f32 mControl;   // a setting's value with its two buttons
    f32 mButton;    // one of them
};

// A row under a finger is kFingerDp density-independent pixels high (the size phones' own settings have), but never
// lower than the ray's; a canvas unit is about 0.85 dp on a phone, 1.6 on a tablet.
const f32 kFingerDp = 44.0f;
const f32 kRayRow = 34.0f;
const f32 kFingerRow = 46.0f;

ModernSizes Sizes()
{
    const bool finger = TouchHints();
    bool ray = false;
#if defined(REG2_VR)
    ray = PortVR::Running();
#endif
    const bool narrow = PortMenuShell::Right() - PortMenuShell::Left() < 700.0f;
    ModernSizes m;
    m.mPointed = finger || ray;
    if (!m.mPointed)
    {
        m.mText = narrow ? 0.84f : 0.92f;
        m.mRow = 22.0f;
        m.mListRow = 30.0f;
        m.mListMin = 22.0f;
        m.mSideRow = 28.0f;
        m.mTitle = 18.0f;
        m.mPart = 24.0f;
        m.mControl = narrow ? 176.0f : 230.0f;
        m.mButton = 20.0f;
        m.mTabs = 1.0f;
        m.mHelp = narrow ? 0.76f : 0.82f;
        return m;
    }
    f32 row = kRayRow;
#if defined(GTA2_TOUCH_CONTROLS)
    if (finger)
    {
        const f32 wanted = kFingerDp * PortTouch::Dp();
        row = wanted < kRayRow ? kRayRow : (wanted > kFingerRow ? kFingerRow : wanted);
    }
#endif
    const f32 k = (row - kRayRow) / (kFingerRow - kRayRow); // 0 for the ray and a tablet, 1 for a phone
    m.mRow = row;
    m.mListRow = row + 2.0f;
    m.mListMin = row - 8.0f;
    m.mSideRow = row;
    m.mTitle = 22.0f;
    m.mPart = row - 4.0f;
    m.mText = narrow ? 0.95f : 1.08f + 0.14f * k;
    m.mHelp = narrow ? 0.85f : 0.95f + 0.10f * k;
    m.mTabs = 1.12f + 0.08f * k;
    m.mControl = narrow ? 200.0f : 250.0f + 40.0f * k;
    m.mButton = row - 4.0f;
    return m;
}

// The page's foot: a finger needs no hints for keys, so the page takes the footer's room (but for the MAP, whose
// gestures are named there).
bool ModernFooter()
{
    return !TouchHints() || sPage == kMapPage;
}

f32 ModernBottom()
{
    return ModernFooter() ? PortMenuShell::kContentBottom : 468.0f;
}

// The options' categories, each with its pages: every options page of the classic menu but CONTROLS, a list of links
// there.
const s32 kMaxParts = 5;
struct ModernCategory
{
    const wchar_t* mName;
    s32 mCount;
    Page mParts[kMaxParts];
};
const ModernCategory kModernCategories[] = {
    {L"GAME", 3, {kGamePage, kPlayerPage, kWorldPage}},
    {L"GRAPHICS", 2, {kGraphicsPage, kEffectsPage}},
    {L"CAMERA", 1, {kCameraPage}},
    {L"DISPLAY", 2, {kDisplayPage, kMinimapPage}},
    {L"SOUND", 1, {kSoundPage}},
    {L"CONTROLS", 5, {kGeneralPage, kAimingPage, kPadPage, kPadLayoutPage, kKeyBindingsPage}},
#if defined(REG2_VR)
    {L"VIRTUAL REALITY", 2, {kVrPage, kVrPadPage}}, // reG2-3D (PLAN-VR)
#endif
};
const s32 kNumModernCategories = GTA2_COUNTOF_S(kModernCategories);

// The page of each category shown last.
Page sModernPart[kNumModernCategories];
// The input is on the row of the category's pages (with sSideFocus false; Parts() says if there is one).
bool sPartFocus;

// The tab row's order, and each tab's name (by PauseTab).
const PauseTab kModernTabs[kNumPauseTabs] = {kMapTab, kBriefTab, kStatsTab, kOptionsTab, kGameTab};
const wchar_t* const kModernTabNames[kNumPauseTabs] = {L"BRIEF", L"MAP", L"STATS", L"OPTIONS", L"GAME"};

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

// The category a page belongs to, -1 for a page that is not an options page.
s32 ModernCategoryOf(Page page)
{
    for (s32 i = 0; i < kNumModernCategories; i++)
    {
        for (s32 p = 0; p < kModernCategories[i].mCount; p++)
        {
            if (kModernCategories[i].mParts[p] == page)
            {
                return i;
            }
        }
    }
    return -1;
}

bool IsOptionsPage(Page page)
{
    return ModernCategoryOf(page) >= 0;
}

// A category's pages shown.
s32 ModernParts(s32 category, Page* pPages)
{
    s32 n = 0;
    for (s32 p = 0; p < kModernCategories[category].mCount; p++)
    {
        const Page page = kModernCategories[category].mParts[p];
        if (PageShown(page))
        {
            pPages[n++] = page;
        }
    }
    return n;
}

// The categories shown (a network game has no GAME pages).
s32 ModernCategories(s32* pCategories)
{
    s32 n = 0;
    Page pages[kMaxParts];
    for (s32 i = 0; i < kNumModernCategories; i++)
    {
        if (!(sNetwork && i == 0) && ModernParts(i, pages) > 0)
        {
            pCategories[n++] = i;
        }
    }
    return n;
}

// The page a category opens on: the one shown last.
Page ModernCategoryPage(s32 category)
{
    Page pages[kMaxParts];
    const s32 count = ModernParts(category, pages);
    for (s32 i = 0; i < count; i++)
    {
        if (pages[i] == sModernPart[category])
        {
            return pages[i];
        }
    }
    return pages[0];
}

// The pages' names on their buttons: a category's first is its general one.
const wchar_t* ModernPartName(s32 category, Page page)
{
    return Translate(page == kModernCategories[category].mParts[0] ? L"GENERAL" : (page == kPadPage ? L"GAMEPAD" : kTitles[page]));
}

// The category the options show: the last one opened, the first if a network game took it away.
Page ModernOptionsPage()
{
    s32 categories[kNumModernCategories];
    const s32 count = ModernCategories(categories);
    for (s32 i = 0; i < count; i++)
    {
        if (categories[i] == ModernCategoryOf(sOptionsPage) && PageShown(sOptionsPage))
        {
            return sOptionsPage;
        }
    }
    return ModernCategoryPage(categories[0]);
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
        sModernPart[ModernCategoryOf(sPage)] = sPage;
    }
    // The row of a category's pages has the input only where there is one.
    Page parts[kMaxParts];
    sPartFocus = sPartFocus && !sSideFocus && IsOptionsPage(sPage) && ModernParts(ModernCategoryOf(sPage), parts) > 1;
}

// The input into the page's settings from the categories or the row of pages; false for a page without a row.
bool ModernEnterRows()
{
    Item items[kMaxItems];
    const s32 rows = Items(sPage, items);
    if (rows <= 0)
    {
        return false;
    }
    sSideFocus = false;
    sPartFocus = false;
    sSelected[sPage] = sSelected[sPage] >= 0 && sSelected[sPage] < rows ? sSelected[sPage] : 0;
    sColumn = PadMode() ? kPadColumn : kKeyColumn;
    return true;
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
        s32 categories[kNumModernCategories];
        const s32 count = ModernCategories(categories);
        s32 index = 0;
        while (index < count - 1 && categories[index] != ModernCategoryOf(sPage))
        {
            index++;
        }
        switch (input)
        {
            case kUp:
            case kDown:
                sPage = ModernCategoryPage(categories[(index + (input == kDown ? 1 : count - 1)) % count]);
                sOptionsPage = sPage;
                *pResult = input == kUp ? kMovedUp : kMovedDown;
                return true;
            case kRight:
            case kSelect:
            {
                // A category of several pages: their row first.
                Page parts[kMaxParts];
                if (ModernParts(ModernCategoryOf(sPage), parts) > 1)
                {
                    sSideFocus = false;
                    sPartFocus = true;
                    *pResult = kEntered;
                }
                else if (ModernEnterRows())
                {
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
    if (IsOptionsPage(sPage))
    {
        Page parts[kMaxParts];
        const s32 count = ModernParts(ModernCategoryOf(sPage), parts);
        if (sPartFocus)
        {
            s32 index = 0;
            while (index < count - 1 && parts[index] != sPage)
            {
                index++;
            }
            switch (input)
            {
                case kLeft:
                    if (index == 0)
                    {
                        sPartFocus = false;
                        sSideFocus = true;
                        *pResult = kWentBack;
                        return true;
                    }
                    sPage = parts[index - 1];
                    *pResult = kLowered;
                    return true;
                case kRight:
                    if (index + 1 < count)
                    {
                        sPage = parts[index + 1];
                        *pResult = kRaised;
                    }
                    return true;
                case kDown:
                case kSelect:
                    *pResult = ModernEnterRows() ? (input == kDown ? kMovedDown : kEntered) : kNothing;
                    return true;
                case kCancel:
                    *pResult = ModernBack();
                    return true;
                default:
                    return true;
            }
        }
        // Up from the first setting: the row of pages.
        if (input == kUp && sSelected[sPage] <= 0 && count > 1 && sCapturing < 0)
        {
            sPartFocus = true;
            *pResult = kMovedUp;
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
    s32 mCats[kNumModernCategories];
    f32 mCatY[kNumModernCategories];
    s32 mNumCats;
    // The category's pages, a button each in the panel's head; none for a category of one page.
    Page mParts[kMaxParts];
    f32 mPartLeft[kMaxParts];
    f32 mPartRight[kMaxParts];
    f32 mPartTop;
    f32 mPartText; // their names' scale
    s32 mNumParts;
    f32 mControl; // the width of a value with its buttons
    f32 mHelpStep;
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

// reG2-3D (turn 1165): a page is moved by a finger's own travel, so a row may stand half outside the window; it is
// drawn clipped (ModernDraw).
bool ModernRowVisible(const Layout& layout, const ModernView& view, s32 i)
{
    return layout.mY[i] + Height(layout.mItems[i], layout.mLineStep) > view.mRowsTop + 0.5f &&
           layout.mY[i] - (layout.mItems[i].mTitle ? Sizes().mTitle : 0.0f) < view.mRowsBottom - 0.5f;
}

// A row whose value is stepped by two buttons at its right end.
bool ModernStepped(const Item& item)
{
    return item.mKind == kSetting || item.mKind == kRadio || item.mKind == kSaveSlot || item.mKind == kPadView;
}

// Where the parts of such a row's value are: a button at either end and between them the value, or for a number its rail
// and the value after it.
struct ModernControl
{
    f32 mLeft;
    f32 mRight;
    f32 mLowerRight; // the button that lowers it ends
    f32 mRaiseLeft;  // the one that raises it starts
    f32 mRailLeft;
    f32 mRailRight;
    f32 mTextLeft;
    f32 mTextRight;
    bool mSlider;
};

ModernControl ModernControlOf(const Layout& layout, const ModernView& view, const Item& item)
{
    const f32 button = Sizes().mButton;
    ModernControl c;
    c.mLeft = layout.mColumnX[0];
    c.mRight = c.mLeft + view.mControl;
    c.mLowerRight = c.mLeft + button;
    c.mRaiseLeft = c.mRight - button;
    c.mTextLeft = c.mLowerRight + 5.0f;
    c.mTextRight = c.mRaiseLeft - 5.0f;
    c.mRailLeft = c.mTextLeft + 4.0f;
    c.mRailRight = c.mRailLeft + (c.mTextRight - c.mTextLeft) * 0.58f;
    Slider slider;
    c.mSlider = GetSlider(item, &slider);
    if (c.mSlider)
    {
        c.mTextLeft = c.mRailRight + 7.0f;
    }
    return c;
}

// A text between two points, about their middle or from the left one, drawn smaller where it would not fit.
void ModernFit(const wchar_t* pText, f32 left, f32 right, f32 rowTop, f32 rowHeight, bool centre, bool selected, bool dim)
{
    f32 width = TextAt(pText, 0, 0, MenuFont(), selected, false, false);
    const f32 room = right - left;
    TextScaleScope fit(width > room && width > 0 ? sTextScale * Max(0.45f, room / width) : sTextScale);
    width = TextAt(pText, 0, 0, MenuFont(), selected, false, false);
    Text(pText, centre ? (left + right - width) / 2 : left, rowTop + (rowHeight - kModernLine * sTextScale) / 2 - kModernLine * sTextScale * kModernInk,
         MenuFont(), selected, dim);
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
        Text(pSecond, centre ? middle - Width(pSecond, font) / 2 : x, y + kModernLine * sTextScale + 1.0f, font, false, dim);
    }
    return lines;
}

// The height of the saves page's city tabs.
f32 ModernCitiesHeight()
{
    return Sizes().mPointed ? 44.0f : 32.0f;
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
    *pY = view.mPanel[1] + (ModernCitiesHeight() - kModernLine * sTextScale) / 2;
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
    const ModernSizes sizes = Sizes();

    view.mTabs = sPauseTabsActive;
    view.mTop = view.mTabs ? PortMenuShell::kContentTopTabs : PortMenuShell::kContentTop;
    view.mBottom = ModernBottom();
    view.mHelpStep = kModernLine * sizes.mHelp + 1.0f;
    view.mOptions = options;
    view.mRows = !unavailable && !content;
    view.mCentred = !options && !saves;

    // The categories' column, as wide as its longest name.
    f32 left = PortMenuShell::Left();
    if (options)
    {
        view.mNumCats = ModernCategories(view.mCats);
        f32 widest = 0;
        for (s32 i = 0; i < view.mNumCats; i++)
        {
            widest = Max(widest, TextAt(Translate(kModernCategories[view.mCats[i]].mName), 0, 0, normal, true, false, false));
            view.mCatY[i] = view.mTop + 6 + static_cast<f32>(i) * sizes.mSideRow;
        }
        // At most a third of the page: a longer name is drawn smaller.
        const f32 most = (PortMenuShell::Right() - PortMenuShell::Left()) * 0.31f;
        view.mSideRight = PortMenuShell::Left() + (widest + 30 < most ? Max(widest + 30, most * 0.75f) : most);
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
    const f32 panelLeft = options || saves || content ? left : Max(PortMenuShell::Left(), 320.0f - (sizes.mPointed ? kFingerListHalf : kModernListHalf));
    const f32 panelRight = options || saves || content ? PortMenuShell::Right() : 640.0f - panelLeft;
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
                widths[c] = Max(widths[c], Width(texts[c], normal));
            }
        }
    }

    sTextScale = bodyScale;

    // The columns: a setting's value in the same place on every options page, further right only for longer names;
    // the bindings' three after the names; the saves' on the panel's right.
    const f32 nameX = panelLeft + (view.mCentred ? 18.0f : 14.0f);
    const f32 rowRight = panelRight - (sizes.mPointed ? 14.0f : 12.0f); // the scroll bar has the room after it
    layout.mCount = count;
    layout.mControls = controls;
    layout.mColumns = columns;
    layout.mX = nameX;
    layout.mOffsetY = 0;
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
        // The value with its buttons at the rows' right end, as wide on every page; a list's (the radio's station, the
        // slot a game is saved in) as wide as its longest value, up to over half of the panel.
        const f32 room = rowRight - nameX;
        const f32 widest = widths[0] + 2 * sizes.mButton + 24;
        view.mControl = options ? sizes.mControl : Max(sizes.mControl, widest < room * 0.6f ? widest : room * 0.6f);
        layout.mColumnX[0] = rowRight - view.mControl;
    }

    // The rows, from the top of their window: closer together before the page scrolls.
    f32 rel[kMaxItems];
    f32 total = 0;
    for (f32 step = (options || saves || content) ? (controls && !sizes.mPointed ? sizes.mRow : (controls ? kRayRow : sizes.mRow)) : sizes.mListRow;; step--)
    {
        layout.mLineStep = step;
        f32 y = 0;
        for (s32 i = 0; i < count; i++)
        {
            if (pItems[i].mTitle)
            {
                y += (i ? kModernTitleGap : 0) + sizes.mTitle;
            }
            else if (pItems[i].mGap && i)
            {
                y += kModernGap;
            }
            rel[i] = y;
            y += Height(pItems[i], step);
        }
        total = y;
        // Only a list's rows get closer before it scrolls: its panel grows with them.
        if (options || saves || content || step <= sizes.mListMin || total <= view.mBottom - view.mTop - 36 - 2 * view.mHelpStep)
        {
            break;
        }
    }
    view.mTotal = total;

    wchar_t question[kTextLength + 48];
    const f32 questionHeight = ModernQuestion(question, GTA2_COUNTOF(question))
                                   ? ModernLines(question, 0, 0, panelRight - panelLeft - 36, true, false, false) * (kModernLine * sTextScale + 1) + 10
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
            view.mHelpY = view.mBottom - 6 - 2 * view.mHelpStep;
            view.mRowsBottom = view.mHelpY - 8;
            const s32 category = ModernCategoryOf(sPage);
            view.mNumParts = ModernParts(category, view.mParts);
            view.mNumParts = view.mNumParts > 1 ? view.mNumParts : 0;
            if (view.mNumParts)
            {
                // The buttons across the panel, each as wide as its name needs; all smaller if they do not fit.
                f32 names[kMaxParts];
                f32 all = 0;
                for (s32 i = 0; i < view.mNumParts; i++)
                {
                    names[i] = TextAt(ModernPartName(category, view.mParts[i]), 0, 0, normal, true, false, false);
                    all += names[i];
                }
                const f32 gaps = 4.0f * static_cast<f32>(view.mNumParts - 1);
                const f32 room = panelRight - panelLeft - 12 - gaps;
                const f32 most = sizes.mPointed ? 32.0f : 24.0f;
                const f32 least = 14.0f;
                view.mPartText = all + least * view.mNumParts > room ? (room - least * view.mNumParts) / all : 1.0f;
                const f32 spare = (room - all * view.mPartText) / static_cast<f32>(view.mNumParts);
                const f32 pad = spare < most ? spare : most;
                view.mPartTop = view.mTop + 5;
                f32 x = panelLeft + 6;
                for (s32 i = 0; i < view.mNumParts; i++)
                {
                    view.mPartLeft[i] = x;
                    view.mPartRight[i] = x + names[i] * view.mPartText + pad;
                    x = view.mPartRight[i] + 4;
                }
                view.mRowsTop = view.mPartTop + sizes.mPart + 7;
            }
            if (controls)
            {
                view.mHeadY = view.mRowsTop;
                view.mRowsTop += layout.mLineStep;
            }
        }
        if (saves)
        {
            // The cities, then the columns' headings, then the saves.
            view.mHeadY = view.mTop + ModernCitiesHeight() + 2;
            view.mRowsTop = view.mHeadY + 24;
        }
    }
    else if (view.mRows)
    {
        // A list or a question: the panel around its rows, in the middle of the page, with room for two lines of help.
        const f32 height = 14 + questionHeight + total + 12 + 2 * view.mHelpStep + 10;
        const f32 top = Max(view.mTop, (view.mTop + view.mBottom - height) / 2);
        view.mPanel[0] = panelLeft;
        view.mPanel[1] = top;
        view.mPanel[2] = panelRight;
        view.mPanel[3] = top + height < view.mBottom ? top + height : view.mBottom;
        view.mPanelDrawn = true;
        view.mQuestionY = questionHeight > 0 ? top + 14 : 0.0f;
        view.mRowsTop = top + 14 + questionHeight;
        view.mHelpY = view.mPanel[3] - 10 - 2 * view.mHelpStep;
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
        const f32 above = pItems[selected].mTitle ? sizes.mTitle : 0.0f;
        const f32 rowTop = selected ? rel[selected] - above : 0.0f;
        const f32 rowBottom = rel[selected] + Height(pItems[selected], layout.mLineStep);
        scroll = scroll > rowTop ? rowTop : scroll;
        scroll = scroll < rowBottom - window ? rowBottom - window : scroll;
        scroll = scroll > total - window ? total - window : (scroll < 0 ? 0 : scroll);
        view.mRowRight = rowRight + 3; // the scroll bar's
    }
    view.mScroll = scroll;
    for (s32 i = 0; i < count; i++)
    {
        layout.mY[i] = view.mRowsTop + rel[i] - scroll;
    }
    layout.mUnderPage = view.mHelpY;
    layout.mBottom = view.mPanel[3];
}

// The row under a canvas point, -1 if none.
s32 ModernLineAt(const Layout& layout, const ModernView& view, f32 x, f32 y)
{
    if (!view.mRows || x < view.mRowLeft || x >= view.mRowRight || y < view.mRowsTop || y >= view.mRowsBottom)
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

// In the headset the pause menu's pages have a button back to its own page in the logo's place.
bool ModernBackButton()
{
#if defined(REG2_VR)
    return PortVR::Running() && sPauseTabsActive && !sNetwork;
#else
    return false;
#endif
}

// The header has the logo before the tabs.
bool ModernTabsLogo()
{
    return !ModernBackButton() && PortMenuShell::Right() - PortMenuShell::Left() >= 760.0f;
}

// The tab row: where each tab's label starts (by position in the row) and its width. Returns the labels' text scale:
// 1, or less in a language whose names are too long for the row (Russian: the last tab ended past the frame).
f32 ModernTabsLayout(f32* pX, f32* pWidths)
{
    TextScaleScope tabs(1.0f);
    // From the logo, where the screen is wide enough for one, to the closing button.
    const f32 left = PortMenuShell::Left() + (ModernTabsLogo() ? PortMenuShell::kLogoWidth + 22.0f : (ModernBackButton() ? PortMenuShell::kCloseWidth + 20.0f : 8.0f));
    const f32 right = PortMenuShell::Right() - PortMenuShell::kCloseWidth - 14.0f;
    f32 total = 0;
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        const wchar_t* pLabel = Translate(kModernTabNames[kModernTabs[i]]);
        pWidths[i] = Max(TextAt(pLabel, 0, 0, MenuFont(), false, false, false), TextAt(pLabel, 0, 0, MenuFont(), true, false, false));
        total += pWidths[i];
    }
    const f32 kTightGap = 12.0f;
    const f32 most = right - left - kTightGap * (kNumPauseTabs - 1);
    const f32 wanted = Sizes().mTabs;
    const f32 scale = total * wanted > most ? most / total : wanted;
    const f32 room = (right - left - total * scale) / (kNumPauseTabs - 1);
    const f32 gap = room < kModernTabGap ? room : kModernTabGap;
    // Turn 1219: in the middle of the page, or as near to it as the logo and the closing button let the row come.
    const f32 row = total * scale + gap * (kNumPauseTabs - 1);
    f32 x = Max(left, std::min((PortMenuShell::Left() + PortMenuShell::Right() - row) / 2, right - row));
    for (s32 i = 0; i < kNumPauseTabs; i++)
    {
        pWidths[i] *= scale;
        pX[i] = x;
        x += pWidths[i] + gap;
    }
    return scale;
}

// The tab under a canvas point (a PauseTab), -1 if none.
s32 ModernTabAt(f32 x, f32 y)
{
    if (y < 0.0f || y >= PortMenuShell::kTabsRuleY + 3)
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
            // A bar behind the tab, stronger while the row has the input. No line of its own on the header's rule: it
            // read as a thicker stretch of it (turn 1221).
            PortMenuShell::Fill(tabX[i] - 8, 6.0f, tabX[i] + widths[i] + 8, PortMenuShell::kTabsRuleY, PortMenuShell::kLine,
                                sPauseTabBar ? 0.14f : 0.08f);
        }
        else if (kModernTabs[i] == sPauseTabHover)
        {
            // Under the pointer: a fainter bar, as nothing opens before the click (turn 1127).
            PortMenuShell::Fill(tabX[i] - 8, 6.0f, tabX[i] + widths[i] + 8, PortMenuShell::kTabsRuleY, PortMenuShell::kLine,
                                0.06f);
        }
        const f32 width = TextAt(pLabel, 0, 0, MenuFont(), selected, false, false);
        Text(pLabel, tabX[i] + (widths[i] - width) / 2, textY, MenuFont(), selected);
    }
}

// The pointer is on the closing button, or on the one back to the headset's page.
bool sCloseHover;
bool sBackHover;

// The header with its tabs or title and the closing button, and the footer with its hints, over a page already drawn.
void ModernChrome()
{
    const wchar_t* pTitle = Title();
    // reG2-3D (turn 1165): the pause menu's tabs are its header (the lit one is the page's title), which leaves the page
    // the height of a row of its own; the options out of a game have the title there.
    PortMenuShell::Header(!sPauseTabsActive, false);
    if (sPauseTabsActive)
    {
        if (ModernTabsLogo())
        {
            PortMenuShell::Logo(PortMenuShell::Left() + PortMenuShell::kLogoWidth * 0.5f, PortMenuShell::kLogoMiddleY, PortMenuShell::kLogoWidth);
        }
        else if (ModernBackButton())
        {
            PortMenuShell::BackButton(sBackHover);
        }
        ModernDrawTabs();
    }
    else
    {
        DrawPageTitle(pTitle, sLeft + PortMenuShell::Left() * sScale, sTop + PortMenuShell::kTitleY * sScale, sScale);
    }
    PortMenuShell::Close(sCloseHover);
    if (ModernFooter())
    {
        PortMenuShell::FooterRule();
        DrawPauseHints(sScale, sLeft, sTop);
    }
}

// What the closing button does: a question is answered no, any other page closes the menu.
Result ModernClose()
{
    sDragging = false;
    if (sCapturing >= 0)
    {
        sCapturing = -1;
        return kWentBack;
    }
    // A tab's own page (LOAD's warning) is no question to be answered first.
    const bool question = sPage == kDeletePage || sPage == kLoadPage || sPage == kQuitPage;
    return question && !(sPauseTabsActive && sPage == TabRootPage(sPauseTab)) ? Back() : kClosed;
}

// A value with its buttons: the button either way, and between them the value, or a number's rail with its knob and the
// value after it.
void ModernDrawControl(const ModernControl& c, const Item& item, const wchar_t* pValue, f32 top, f32 height, bool selected, bool dim)
{
    // The classic menu's "<  ON FOOT  >": the buttons are its arrows here.
    wchar_t view[kTextLength];
    if (item.mKind == kPadView)
    {
        while (*pValue == L'<' || *pValue == L' ')
        {
            pValue++;
        }
        wcsncpy(view, pValue, kTextLength - 1);
        view[kTextLength - 1] = 0;
        for (size_t n = wcslen(view); n && (view[n - 1] == L'>' || view[n - 1] == L' ');)
        {
            view[--n] = 0;
        }
        pValue = view;
    }
    const f32 middle = top + height / 2;
    const f32 half = (Sizes().mButton < height ? Sizes().mButton : height) / 2 - 1.0f;
    if (!dim)
    {
        const u32 plate = selected ? PortMenuShell::kDarkRed : 0x2E3038;
        const f32 arrow = half * 0.75f;
        PortMenuShell::Fill(c.mLeft, middle - half, c.mLowerRight, middle + half, plate, 0.9f);
        PortMenuShell::Fill(c.mRaiseLeft, middle - half, c.mRight, middle + half, plate, 0.9f);
        PortMenuShell::Arrow((c.mLeft + c.mLowerRight) / 2, middle, arrow, true, selected ? 0xFFFFFF : 0xB8BAC4);
        PortMenuShell::Arrow((c.mRaiseLeft + c.mRight) / 2, middle, arrow, false, selected ? 0xFFFFFF : 0xB8BAC4);
    }
    Slider slider;
    if (c.mSlider && GetSlider(item, &slider))
    {
        const f32 share = slider.mMax > slider.mMin ? static_cast<f32>(slider.mValue - slider.mMin) / static_cast<f32>(slider.mMax - slider.mMin) : 0.0f;
        const f32 knob = c.mRailLeft + (c.mRailRight - c.mRailLeft) * share;
        const f32 thick = height > 30.0f ? 2.5f : 1.5f, grip = height > 30.0f ? 8.0f : 5.5f;
        PortMenuShell::Fill(c.mRailLeft, middle - thick, c.mRailRight, middle + thick, PortMenuShell::kLine, dim ? 0.10f : 0.22f);
        PortMenuShell::Fill(c.mRailLeft, middle - thick, knob, middle + thick, PortMenuShell::kRed, dim ? 0.4f : 1.0f);
        PortMenuShell::Fill(knob - grip * 0.4f, middle - grip, knob + grip * 0.4f, middle + grip, 0xFFFFFF, dim ? 0.3f : (selected ? 1.0f : 0.8f));
    }
    ModernFit(pValue, c.mTextLeft, c.mTextRight, top, height, true, selected, dim);
}

// A group's title: the frontend's small red and white font with a dark red rule up to right.
void ModernTitle(const wchar_t* pTitle, f32 x, f32 y, f32 right)
{
    const f32 size = 4.0f / 3 * sTextScale;
    wchar_t text[kTextLength];
    wcsncpy(text, pTitle, kTextLength - 1);
    text[kTextLength - 1] = 0;
    DrawString(text, Fx(sLeft + x * sScale), Fx(sTop + y * sScale), gFrontendFont6, Fx(sScale * size), palette_types_enum::sprites_2, 0, 0,
               0);
    const f32 width = Frontend::GetMaxTextWidth(text, gFrontendFont6) * size;
    PortMenuShell::Rule(x + width + 6, right, y + 9 * sTextScale, PortMenuShell::kDarkRed);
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
        TextScaleScope body(Sizes().mText);
        Layout layout;
        ModernView view;
        ModernLayout(&layout, &view);
        const s16 normal = MenuFont();
        const bool pageFocus = !(sPauseTabsActive && sPauseTabBar);
        // reG2-3D (turn 1012): the letters, not the font's line, in the row's middle (kFrontInk, menu_front.inl)
        const f32 textY = (layout.mLineStep - kModernLine * sTextScale) / 2 - kModernLine * sTextScale * kModernInk;

        // The categories.
        if (view.mOptions)
        {
            PortMenuShell::Panel(PortMenuShell::Left(), view.mTop, view.mSideRight, view.mBottom);
            const f32 sideRow = Sizes().mSideRow;
            for (s32 i = 0; i < view.mNumCats; i++)
            {
                const bool current = view.mCats[i] == ModernCategoryOf(sPage);
                if (current)
                {
                    PortMenuShell::SelectedRow(PortMenuShell::Left() + 4, view.mCatY[i], view.mSideRight - 4, view.mCatY[i] + sideRow,
                                               pageFocus && sSideFocus);
                }
                ModernFit(Translate(kModernCategories[view.mCats[i]].mName), PortMenuShell::Left() + 14, view.mSideRight - 8, view.mCatY[i], sideRow, false,
                          current, false);
            }
        }
        if (view.mPanelDrawn)
        {
            PortMenuShell::Panel(view.mPanel[0], view.mPanel[1], view.mPanel[2], view.mPanel[3]);
        }

        // The category's pages: a button each, the one shown lit.
        for (s32 i = 0; i < view.mNumParts; i++)
        {
            const bool current = view.mParts[i] == sPage;
            const f32 bottom = view.mPartTop + Sizes().mPart;
            const bool focused = current && pageFocus && sPartFocus;
            PortMenuShell::Fill(view.mPartLeft[i], view.mPartTop, view.mPartRight[i], bottom, current ? PortMenuShell::kDarkRed : 0x2E3038,
                                current ? 0.95f : 0.6f);
            if (current)
            {
                PortMenuShell::Fill(view.mPartLeft[i], bottom - PortMenuShell::kRuleThick, view.mPartRight[i], bottom,
                                    focused ? 0xFFFFFF : PortMenuShell::kRed, 1.0f, true);
            }
            TextScaleScope part(sTextScale * view.mPartText);
            ModernFit(ModernPartName(ModernCategoryOf(sPage), view.mParts[i]), view.mPartLeft[i] + 2, view.mPartRight[i] - 2, view.mPartTop,
                      Sizes().mPart, true, false, false);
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
                PortMenuShell::Arrow(before, tabY + kModernLine * sTextScale / 2, 8.0f, true, PortMenuShell::kRed);
                PortMenuShell::Arrow(after, tabY + kModernLine * sTextScale / 2, 8.0f, false, PortMenuShell::kRed);
            }
            for (s32 i = 0; i < PortSaves::kNumCities; i++)
            {
                const bool current = i == sTab;
                const f32 width = TextAt(Translate(kCities[i]), 0, 0, normal, current, false, false);
                Text(Translate(kCities[i]), tabX[i] + (widths[i] - width) / 2, tabY, normal, current || (i == sTabHover && sTabEnabled[i]),
                     !sTabEnabled[i]);
                if (current)
                {
                    PortMenuShell::Rule(tabX[i] - 4, tabX[i] + widths[i] + 4, view.mTop + ModernCitiesHeight() - 1 - PortMenuShell::kRuleThick,
                                        PortMenuShell::kRed);
                }
            }
            PortMenuShell::Fill(view.mPanel[0] + 10, view.mTop + ModernCitiesHeight() - 1, view.mPanel[2] - 10, view.mTop + ModernCitiesHeight(), PortMenuShell::kLine, 0.10f);
            if (layout.mCount > 0)
            {
                for (s32 c = 0; c < kSaveColumns; c++)
                {
                    Text(Translate(kSaveHeadings[c]), layout.mColumnX[c], view.mHeadY + (24.0f - kModernLine * sTextScale) / 2, normal, false, true);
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
        const bool rowFocus = pageFocus && !(view.mOptions && (sSideFocus || sPartFocus));
        PortMenuShell::Clip(view.mRowsTop, view.mRowsBottom);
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
            if (item.mTitle)
            {
                ModernTitle(Translate(item.mTitle), layout.mX, y - Sizes().mTitle + 2, view.mRowRight - 8);
            }
            // A hairline between two rows leads the eye from a name to its value.
            if (view.mOptions && i + 1 < layout.mCount && !layout.mItems[i + 1].mTitle)
            {
                PortMenuShell::Fill(view.mRowLeft + 8, y + rowHeight - 0.5f, view.mRowRight - 8, y + rowHeight + 0.5f, PortMenuShell::kLine, 0.06f);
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
            if (ModernStepped(item))
            {
                const ModernControl control = ModernControlOf(layout, view, item);
                ModernFit(ItemName(item), layout.mX, control.mLeft - 8, y, layout.mLineStep, false, selected, dim);
                ModernDrawControl(control, item, texts[0], y, layout.mLineStep, selected, dim);
            }
            else
            {
                ModernFit(ItemName(item), layout.mX, layout.mColumns > 1 ? layout.mColumnX[0] - 2 : view.mRowRight - 8, y, layout.mLineStep, false, selected,
                          dim);
                Text(texts[0], layout.mColumnX[0], y + textY, normal, selected, dim);
            }
            for (s32 c = 1; c < layout.mColumns && (item.mKind == kBinding || item.mKind == kSave); c++)
            {
                // A pad button's picture, as printed on the pad used last; the directions in words.
                const s32 code = item.mKind == kBinding && c == kPadColumn && sCapturing != item.mArg ? GetBinding(c, item.mArg) : -1;
                if (code >= 0 && code < 12 && PortPrompts::Available())
                {
                    GlyphAt(static_cast<PortPrompts::Glyph>(code), layout.mColumnX[c], y + layout.mLineStep / 2 - kTextMiddle, true, selected,
                            kModernLine * sTextScale);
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
        }
        PortMenuShell::Unclip();
        sTextScale = bodyScale;
        if (view.mRows && view.mTotal > view.mRowsBottom - view.mRowsTop)
        {
            const f32 window = view.mRowsBottom - view.mRowsTop;
            PortMenuShell::ScrollBar(view.mPanel[2] - 7, view.mRowsTop, view.mRowsBottom, view.mScroll / view.mTotal, window / view.mTotal);
        }

        // GAMEPAD LAYOUT's pad picture and its labels between the rows and the help, at the panel's width.
        if ((sPage == kPadLayoutPage || sPage == kVrPadPage) && layout.mCount > 0)
        {
            const f32 areaTop = layout.mY[layout.mCount - 1] + layout.mLineStep + 6;
            const f32 areaBottom = view.mHelpY - 10;
            const f32 fit = (view.mPanel[2] - view.mPanel[0] - 8) / 640.0f;
            const f32 padScale = scale * fit;
            const f32 padLeft = left + (view.mPanel[0] + view.mPanel[2]) / 2 * scale - 320.0f * padScale;
#if defined(REG2_VR)
            if (sPage == kVrPadPage) // reG2-3D (PLAN-VR, turn 1183)
            {
                PortPadLayout::DrawVr(padScale, padLeft, top, areaTop / fit, areaBottom / fit);
            }
            else
#endif
            {
                PortPadLayout::Draw(padScale, padLeft, top, areaTop / fit, areaBottom / fit);
            }
        }

        // The help strip: the selected row's help, or what it needs while it is greyed.
        if (view.mHelpY > 0 && view.mRows)
        {
            if (view.mOptions)
            {
                PortMenuShell::Fill(view.mPanel[0] + 10, view.mHelpY - 5, view.mPanel[2] - 10, view.mHelpY - 4, PortMenuShell::kLine, 0.10f);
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
                                   ? QuitHelp()
                                   : (item.mKind == kQuit && item.mArg && !sNetwork ? L"PROGRESS SINCE YOUR LAST SAVE WILL BE LOST" : pHelp));
                pHelp = pHelp ? Translate(pHelp) : NULL;
                if (dim && item.mKind == kSetting)
                {
                    ModernRequirement(item, requirement, GTA2_COUNTOF(requirement));
                    pHelp = requirement;
                }
                if (pHelp)
                {
                    TextScaleScope help(Sizes().mHelp);
                    ModernLines(pHelp, view.mPanel[0] + 14, view.mHelpY, view.mPanel[2] - view.mPanel[0] - 28, view.mCentred, false, true);
                }
            }
        }
    }
    ModernChrome();
}

// A slider's value under the pointer (menu.cpp's SetSliderAt on the rail).
Result ModernSetSliderAt(const Item& item, f32 x, const ModernControl& control)
{
    Slider slider;
    if (!GetSlider(item, &slider))
    {
        return kNothing;
    }
    const f32 steps = (x - control.mRailLeft) * (slider.mMax - slider.mMin) / (control.mRailRight - control.mRailLeft);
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
// reG2-3D (turn 1165): a finger drags the page by its own travel, and a page let go of while it moves runs on and slows
// down. All in canvas units: what the finger moved since the page was laid out last, and the speed (a second's).
f32 sDragged;
f32 sFling;
f32 sDragSpeed;
u32 sDragTime;
u32 sFlingTime;
unsigned sMouseFrame; // the frame ModernMouse last had a page that takes a drag

f32 TakeDragged()
{
    f32 moved = sDragged;
    sDragged = 0;
    const u32 now = timeGetTime();
    if (sFling != 0)
    {
        const f32 seconds = static_cast<f32>(now - sFlingTime < 100 ? now - sFlingTime : 100) / 1000.0f;
        moved += sFling * seconds;
        sFling *= expf(-3.5f * seconds);
        sFling = fabsf(sFling) < 15.0f ? 0.0f : sFling;
    }
    sFlingTime = now;
    return moved;
}

Result ModernMouse(f32 scale, f32 left, f32 top)
{
    float frameX;
    float frameY;
    int leftClicks;
    int rightClicks;
    int wheel;
    const bool moved = port_TakeMouse(&frameX, &frameY, &leftClicks, &rightClicks, &wheel);
    sRoom = Max(0, left / scale - 10);
    const f32 x = (frameX - left) / scale;
    const f32 y = (frameY - top) / scale;
    const bool onClose = PortMenuShell::CloseAt(x, y);
    sCloseHover = moved ? onClose : sCloseHover;
    if (onClose && leftClicks)
    {
        return ModernClose();
    }
    const bool onBack = ModernBackButton() && PortMenuShell::BackAt(x, y);
    sBackHover = moved ? onBack : sBackHover;
    if (onBack && leftClicks && sCapturing < 0)
    {
        return kToHeadset;
    }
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
    TextScaleScope body(Sizes().mText);
    Layout layout;
    ModernView view;
    ModernLayout(&layout, &view);
    // A category: a click shows it, with the input on the column.
    if (view.mOptions && x >= PortMenuShell::Left() && x < view.mSideRight)
    {
        for (s32 i = 0; i < view.mNumCats && leftClicks; i++)
        {
            if (y >= view.mCatY[i] && y < view.mCatY[i] + Sizes().mSideRow)
            {
                sDragging = false;
                sPauseTabBar = false;
                sSideFocus = true;
                if (view.mCats[i] == ModernCategoryOf(sPage))
                {
                    return kNothing;
                }
                sFling = 0;
                sPage = ModernCategoryPage(view.mCats[i]);
                sOptionsPage = sPage;
                return kEntered;
            }
        }
        return kNothing;
    }
    // A page of the category: its button.
    for (s32 i = 0; i < view.mNumParts && leftClicks; i++)
    {
        if (x >= view.mPartLeft[i] - 2 && x < view.mPartRight[i] + 2 && y >= view.mTop && y < view.mRowsTop - (view.mHeadY > 0 ? layout.mLineStep : 0.0f))
        {
            sDragging = false;
            sPauseTabBar = false;
            sSideFocus = false;
            sPartFocus = true;
            sFling = 0;
            if (view.mParts[i] == sPage)
            {
                return kNothing;
            }
            sPage = view.mParts[i];
            sOptionsPage = sPage;
            return kEntered;
        }
    }
    if (sPage == kSavesPage)
    {
        f32 tabX[PortSaves::kNumCities];
        f32 widths[PortSaves::kNumCities];
        f32 tabY;
        ModernCityTabs(view, tabX, widths, &tabY);
        s32 tab = -1;
        if (y >= view.mTop && y < view.mTop + ModernCitiesHeight())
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
        return ModernSetSliderAt(layout.mItems[selected], x, ModernControlOf(layout, view, layout.mItems[selected]));
    }
    // reG2-3D (turn 1165): a finger's drag moves the page by the finger's own travel, and the selection only as far as it
    // has to, to stay on the page: ModernLayout keeps the selected row in view.
    if (view.mRows)
    {
        sMouseFrame = port_FrameCount();
        const f32 travel = TakeDragged();
        const f32 window = view.mRowsBottom - view.mRowsTop;
        if (travel != 0 && view.mTotal > window && layout.mCount > 0)
        {
            f32 scroll = sModernScroll[sPage] - travel;
            const bool end = scroll > view.mTotal - window || scroll < 0;
            sFling = end ? 0 : sFling;
            scroll = scroll > view.mTotal - window ? view.mTotal - window : (scroll < 0 ? 0 : scroll);
            // The rows wholly on the page at that scroll (a group's first with its title): the selection goes to the
            // nearest of them.
            s32 first = -1, last = -1;
            for (s32 i = 0; i < layout.mCount; i++)
            {
                const f32 rowTop = layout.mY[i] - view.mRowsTop + view.mScroll - (i && layout.mItems[i].mTitle ? Sizes().mTitle : 0.0f);
                const f32 rowBottom = layout.mY[i] - view.mRowsTop + view.mScroll + Height(layout.mItems[i], layout.mLineStep);
                if ((i ? rowTop : 0.0f) >= scroll - 0.5f && rowBottom <= scroll + window + 0.5f)
                {
                    first = first < 0 ? i : first;
                    last = i;
                }
            }
            if (first >= 0)
            {
                selected = selected < first ? first : (selected > last ? last : selected);
                sModernScroll[sPage] = scroll;
                sPauseTabBar = false;
            }
            return kNothing;
        }
    }
    // The wheel moves along the rows (and scrolls a long page with them), over the page's panel.
    if (wheel && view.mRows && layout.mCount > 0 && x >= view.mPanel[0] && x < view.mPanel[2] && y >= view.mPanel[1] && y < view.mPanel[3])
    {
        const s32 next = selected + (wheel < 0 ? 1 : -1);
        if (next < 0 || next >= layout.mCount)
        {
            return kNothing;
        }
        selected = next;
        sSideFocus = false;
        sPartFocus = false;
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
        if (view.mOptions && !(sPauseTabsActive && sPauseTabBar))
        {
            sSideFocus = false;
            sPartFocus = false;
        }
    }
    if (!leftClicks)
    {
        return kNothing;
    }
    sSideFocus = false;
    sPartFocus = false;
    sPauseTabBar = false;
    if (!IsEnabled(item))
    {
        return kNothing;
    }
    if (ModernStepped(item) && item.mKind != kPadView)
    {
        const ModernControl control = ModernControlOf(layout, view, item);
        const bool lower = x >= control.mLeft - 4 && x < control.mLowerRight + 2;
        const bool raise = x >= control.mRaiseLeft - 2;
        if (control.mSlider && !lower && !raise && x >= control.mLowerRight + 2)
        {
            sDragging = true;
            return ModernSetSliderAt(item, x, control);
        }
        if (item.mKind == kSaveSlot)
        {
            // Its buttons pick the slot, the rest of the row saves.
            if (lower || raise)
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
            // Left of the value a finger or a ray only picks the setting, to read its help; a mouse, which picks by
            // pointing, raises it there too.
            if (Sizes().mPointed && x < control.mLeft - 4)
            {
                return kNothing;
            }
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
