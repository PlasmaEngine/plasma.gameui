#include <GameUiTest/GameUiTestPCH.h>

#include <Core/ResourceManager/ResourceManager.h>
#include <Foundation/Strings/TranslationLookup.h>
#include <GameUiPlugin/Components/UiBindingState.h>
#include <GameUiPlugin/Elements/UiLayout.h>
#include <GameUiPlugin/Elements/UiRichTextResolve.h>
#include <GameUiPlugin/Elements/UiTextFit.h>
#include <GameUiTest/GameUiTestFont.h>

namespace
{
  constexpr float s_fRichGlyph = 6.0f * 16.0f / 10.0f; ///< one glyph of the test font at 16 px

  /// A font with only "続" (U+7D9A), 10 px wide at its 10 px base size, ascent 8 like the test font.
  plUiFontResourceHandle CreateCjkFont()
  {
    plUiFontResourceHandle hFont = plResourceManager::GetExistingResource<plUiFontResource>("GameUiTestFontCjk");
    if (hFont.IsValid())
      return hFont;

    plUiFontResourceDescriptor desc;
    desc.m_fBaseSize = 10.0f;
    desc.m_fAscent = 8.0f;
    desc.m_fDescent = -2.0f;

    plUiFontGlyph& glyph = desc.m_Glyphs.emplace_back();
    glyph.m_uiCodepoint = 0x7D9A;
    glyph.m_vAtlasSize = plUiVec2U32(9, 9);
    glyph.m_vBearing = plUiVec2(0.5f, 8.0f);
    glyph.m_fAdvance = 10.0f;

    return plResourceManager::GetOrCreateResource<plUiFontResource>("GameUiTestFontCjk", std::move(desc), "GameUiTestFontCjk");
  }

  /// The test font with the CJK font as its runtime fallback.
  plUiFontResourceHandle CreateFontWithFallback()
  {
    const plUiFontResourceHandle hCjk = CreateCjkFont();
    plUiFontResourceHandle hFont = plResourceManager::GetExistingResource<plUiFontResource>("GameUiTestFontFallback");
    if (!hFont.IsValid())
    {
      // the test font's ASCII glyphs
      plUiFontResourceDescriptor desc;
      desc.m_fBaseSize = 10.0f;
      desc.m_fAscent = 8.0f;
      desc.m_fDescent = -2.0f;
      for (plUInt32 cp = 32; cp <= 126; ++cp)
      {
        plUiFontGlyph& glyph = desc.m_Glyphs.emplace_back();
        glyph.m_uiCodepoint = cp;
        glyph.m_vAtlasSize = plUiVec2U32(5, 8);
        glyph.m_vBearing = plUiVec2(0.5f, 8.0f);
        glyph.m_fAdvance = 6.0f;
      }
      hFont = plResourceManager::GetOrCreateResource<plUiFontResource>("GameUiTestFontFallback", std::move(desc), "GameUiTestFontFallback");
    }

    plResourceLock<plUiFontResource> pFont(hFont, plResourceAcquireMode::BlockTillLoaded);
    plUiFontFaces faces;
    faces.m_RuntimeFallbacks.PushBack(hCjk);
    pFont->SetFaces(faces);
    return hFont;
  }

  plUiText* AddText(plUiElement& ref_parent, plStringView sText, const plUiFontResourceHandle& hFont, bool bRich)
  {
    plUiText* pText = PL_DEFAULT_NEW(plUiText);
    pText->m_sName = "Label";
    pText->m_sText = sText;
    pText->m_hFont = hFont;
    pText->m_uiFontSize = 16;
    pText->m_bRichText = bRich;
    pText->m_vAnchorMin = plVec2(0.0f);
    pText->m_vAnchorMax = plVec2(1.0f);
    ref_parent.m_Children.PushBack(pText);
    return pText;
  }

  float Width(plStringView sMarkup, const plUiFontResourceHandle& hFont, float fWrap = 0.0f, plUInt32* pLines = nullptr)
  {
    plUiRichTextResolver resolver;
    resolver.Resolve(sMarkup, true, hFont, 16.0f, 0.0f, 1.0f, true);

    plUiRichLayout layout;
    resolver.Layout(fWrap, 1.0f, layout);
    if (pLines != nullptr)
      *pLines = layout.m_Lines.GetCount();
    return layout.m_vSize.x;
  }
} // namespace

PL_CREATE_SIMPLE_TEST_GROUP(GameUiRichText);

PL_CREATE_SIMPLE_TEST(GameUiRichText, Parse)
{
  PL_TEST_BLOCK(plTestBlock::Enabled, "Runs and entities")
  {
    plUiRichTextDocument doc;
    plUiRichText::Parse("Hello <b>bold</b> &amp; <color=#ff0000>red</color>", doc);
    PL_TEST_INT(doc.m_Runs.GetCount(), 4);
    PL_TEST_INT(doc.m_Issues.GetCount(), 0);
    PL_TEST_STRING(doc.m_Runs[0].m_sText, "Hello ");
    PL_TEST_BOOL(doc.m_Runs[1].m_Style.m_bBold);
    PL_TEST_STRING(doc.m_Runs[2].m_sText, " & ");
    PL_TEST_BOOL(!doc.m_Runs[2].m_Style.m_bBold);
    PL_TEST_BOOL(doc.m_Runs[3].m_Style.m_bHasColor);
    PL_TEST_INT(doc.m_Runs[3].m_Style.m_Color.r, 255);
    PL_TEST_INT(doc.m_Runs[3].m_Style.m_Color.g, 0);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Entities in a link id")
  {
    plUiRichTextDocument doc;
    plUiRichText::Parse("<link=\"a&amp;b&quot;c\">x</link>", doc);
    PL_TEST_INT(doc.m_Runs.GetCount(), 1);
    PL_TEST_STRING(doc.m_Runs[0].m_Style.m_sLink, "a&b\"c");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Sizes, images and breaks")
  {
    plUiRichTextDocument doc;
    plUiRichText::Parse("<size=150%>a</size><size=24>b</size><br><img=Icons/A w=32 h=16 tint=#00ff00>", doc);
    PL_TEST_INT(doc.m_Issues.GetCount(), 0);
    PL_TEST_INT(doc.m_Runs.GetCount(), 4);
    PL_TEST_FLOAT(doc.m_Runs[0].m_Style.m_fSizeScale, 1.5f, 0.001f);
    PL_TEST_FLOAT(doc.m_Runs[1].m_Style.m_fSize, 24.0f, 0.001f);
    PL_TEST_BOOL(doc.m_Runs[2].m_Type == plUiRichTextRun::Type::LineBreak);
    PL_TEST_BOOL(doc.m_Runs[3].m_Type == plUiRichTextRun::Type::Image);
    PL_TEST_STRING(doc.m_Runs[3].m_sImage, "Icons/A");
    PL_TEST_FLOAT(doc.m_Runs[3].m_fImageWidth, 32.0f, 0.001f);
    PL_TEST_FLOAT(doc.m_Runs[3].m_fImageHeight, 16.0f, 0.001f);
    PL_TEST_INT(doc.m_Runs[3].m_ImageTint.g, 255);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Problems stay text and are reported")
  {
    plUiRichTextDocument doc;
    plUiRichText::Parse("<bold>x</bold> <b>open", doc);
    PL_TEST_INT(doc.m_Issues.GetCount(), 3); // two unknown tags, one unclosed
    PL_TEST_STRING(doc.m_Runs[0].m_sText, "<bold>x</bold> ");

    plUiRichText::Parse("<noparse><b>&lt;</noparse>", doc);
    PL_TEST_INT(doc.m_Issues.GetCount(), 0);
    PL_TEST_INT(doc.m_Runs.GetCount(), 1);
    PL_TEST_STRING(doc.m_Runs[0].m_sText, "<b>&lt;");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Plain text and pseudo-localization keep the markup")
  {
    plStringBuilder sPlain;
    plUiRichText::GetPlainText("<b>A</b>&lt;<br>B", sPlain);
    PL_TEST_STRING(sPlain, "A<\nB");

    plStringBuilder sPseudo;
    plUiRichText::PseudoLocalize("<b>Hi</b>", 0.3f, sPseudo);
    PL_TEST_BOOL(sPseudo.StartsWith("<b>"));
    PL_TEST_BOOL(sPseudo.FindSubString("</b>") != nullptr);

    plUiRichTextDocument doc;
    plUiRichText::Parse(sPseudo, doc);
    PL_TEST_INT(doc.m_Issues.GetCount(), 0);
  }
}

PL_CREATE_SIMPLE_TEST(GameUiRichText, Layout)
{
  const plUiFontResourceHandle hFont = plGameUiTestCreateFont("GameUiTestFont");
  plResourceLock<plUiFontResource> pFont(hFont, plResourceAcquireMode::BlockTillLoaded);

  PL_TEST_BLOCK(plTestBlock::Enabled, "Plain runs measure like plain text")
  {
    PL_TEST_FLOAT(Width("Options", hFont), 7 * s_fRichGlyph, 0.01f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Sizes share a baseline")
  {
    plUiRichTextResolver resolver;
    resolver.Resolve("ab<size=200%>c</size>", true, hFont, 16.0f, 0.0f, 1.0f, true);
    plUiRichLayout layout;
    resolver.Layout(0.0f, 1.0f, layout);

    PL_TEST_INT(layout.m_Lines.GetCount(), 1);
    PL_TEST_FLOAT(layout.m_vSize.x, 2 * s_fRichGlyph + 2 * s_fRichGlyph, 0.01f);
    PL_TEST_FLOAT(layout.m_Lines[0].m_fAscent, 32.0f * 0.8f, 0.01f); // the big run's ascent
    PL_TEST_FLOAT(layout.m_vSize.y, 32.0f, 0.01f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Faux bold widens its glyphs")
  {
    const float fBold = 2.0f * plUiRichTextResolver::FauxBoldAmount * 16.0f;
    PL_TEST_FLOAT(Width("<b>ab</b>", hFont), 2 * (s_fRichGlyph + fBold), 0.01f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Wrap across runs")
  {
    plUInt32 uiLines = 0;
    const float fWidth = Width("aaa <i>bbb</i> ccc", hFont, 8.0f * s_fRichGlyph, &uiLines);
    PL_TEST_INT(uiLines, 2);
    PL_TEST_FLOAT(fWidth, 7 * s_fRichGlyph, 0.01f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Images take their size")
  {
    // the layout directly: resolving would load the texture, which needs a renderer
    plUiRichTextDocument doc;
    plUiRichText::Parse("a<img=Icons/A w=20 h=10>b", doc);
    PL_TEST_INT(doc.m_Runs.GetCount(), 3);

    plUiRichLayoutRun runs[3];
    for (plUiRichLayoutRun& run : runs)
    {
      run.m_Fonts[0] = &pFont->GetFontData();
      run.m_uiFontCount = 1;
    }
    runs[1].m_vImageSize = plVec2(20.0f, 10.0f);

    plUiRichLayout layout;
    plUiRichTextLayout::Layout(doc, plArrayPtr<const plUiRichLayoutRun>(runs), 0.0f, 1.0f, layout);
    PL_TEST_FLOAT(layout.m_vSize.x, 2 * s_fRichGlyph + 20.0f, 0.01f);

    // the dots after a cut image are text, from a text run, and never part of a link
    PL_TEST_BOOL(plUiRichTextLayout::ApplyEllipsis(layout, plArrayPtr<const plUiRichLayoutRun>(runs), plVec2(2 * s_fRichGlyph + 5.0f, 0.0f)));
    const plUiRichPlaced& dot = layout.m_Lines[0].m_Items.PeekBack();
    PL_TEST_INT(dot.m_uiCodepoint, '.');
    PL_TEST_BOOL(dot.m_bEllipsis);
    PL_TEST_BOOL(dot.m_uiRun != 1);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Ellipsis cuts with dots")
  {
    plUiRichTextResolver resolver;
    resolver.Resolve("<b>Einstellungen</b>", true, hFont, 16.0f, 0.0f, 1.0f, true);
    plUiRichLayout layout;
    resolver.Layout(0.0f, 1.0f, layout);
    PL_TEST_BOOL(plUiRichTextLayout::ApplyEllipsis(layout, resolver.GetRuns(), plVec2(8.0f * s_fRichGlyph, 0.0f)));
    PL_TEST_BOOL(layout.m_vSize.x <= 8.0f * s_fRichGlyph + 0.01f);
    PL_TEST_INT(layout.m_Lines[0].m_Items.PeekBack().m_uiCodepoint, '.');
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Shrink finds the largest size that fits")
  {
    plUiRichTextResolver resolver;
    resolver.Resolve("Options", true, hFont, 16.0f, 0.0f, 1.0f, true);
    bool bFits = false;
    const float fScale = resolver.Shrink(false, 1.0f, plVec2(3.5f * s_fRichGlyph, 1000.0f), 0.25f, bFits);
    PL_TEST_BOOL(bFits);
    PL_TEST_FLOAT(fScale, 0.5f, 0.01f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Measure and fit content use the rich layout")
  {
    plUiPanel root;
    plUiText* pText = AddText(root, "<size=200%>ab</size>", hFont, true);
    plUiLayoutContext context;
    context.m_bWaitForFonts = true;
    PL_TEST_FLOAT(plUiLayout::MeasureContent(pText, &context).x, 4 * s_fRichGlyph, 0.01f);
  }
}

PL_CREATE_SIMPLE_TEST(GameUiRichText, Links)
{
  const plUiFontResourceHandle hFont = plGameUiTestCreateFont("GameUiTestFont");

  plUiRichTextResolver resolver;
  resolver.Resolve("Read <link=terms>the terms</link>.", true, hFont, 16.0f, 0.0f, 1.0f, true);
  plUiRichLayout layout;
  resolver.Layout(0.0f, 1.0f, layout);

  const float lineStart[] = {0.0f};
  plUInt32 uiLine = 0;
  plUInt32 uiItem = 0;

  PL_TEST_BLOCK(plTestBlock::Enabled, "A point on the link finds its run")
  {
    PL_TEST_BOOL(plUiRichTextLayout::HitTest(layout, lineStart, plVec2(6.5f * s_fRichGlyph, 8.0f), uiLine, uiItem));
    const plUiRichPlaced& placed = layout.m_Lines[uiLine].m_Items[uiItem];
    PL_TEST_STRING(resolver.GetDocument()->m_Runs[placed.m_uiRun].m_Style.m_sLink, "terms");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "A point before it does not")
  {
    PL_TEST_BOOL(plUiRichTextLayout::HitTest(layout, lineStart, plVec2(1.5f * s_fRichGlyph, 8.0f), uiLine, uiItem));
    const plUiRichPlaced& placed = layout.m_Lines[uiLine].m_Items[uiItem];
    PL_TEST_BOOL(resolver.GetDocument()->m_Runs[placed.m_uiRun].m_Style.m_sLink.IsEmpty());
    PL_TEST_BOOL(!plUiRichTextLayout::HitTest(layout, lineStart, plVec2(1.5f * s_fRichGlyph, 200.0f), uiLine, uiItem));
  }
}

PL_CREATE_SIMPLE_TEST_GROUP(GameUiFonts);

PL_CREATE_SIMPLE_TEST(GameUiFonts, RuntimeFallback)
{
  const plUiFontResourceHandle hFont = CreateFontWithFallback();

  PL_TEST_BLOCK(plTestBlock::Enabled, "A plain text uses the chain")
  {
    plUiPanel root;
    plUiText* pText = AddText(root, "Ok\xE7\xB6\x9A", hFont, false);
    PL_TEST_BOOL(plUiLayout::UsesRichLayout(pText, hFont));
    PL_TEST_BOOL(!plUiLayout::UsesRichLayout(pText, plGameUiTestCreateFont("GameUiTestFont")));

    plUiRichTextResolver resolver;
    resolver.Resolve(pText->m_sText, false, hFont, 16.0f, 0.0f, 1.0f, true);
    PL_TEST_INT(resolver.GetRuns()[0].m_uiFontCount, 2);

    plUiRichLayout layout;
    resolver.Layout(0.0f, 1.0f, layout);
    const plUiRichPlaced& cjk = layout.m_Lines[0].m_Items[2];
    PL_TEST_BOOL(cjk.m_pGlyph != nullptr);
    PL_TEST_INT(cjk.m_uiFont, 1);
    PL_TEST_FLOAT(layout.m_vSize.x, 2 * s_fRichGlyph + 16.0f, 0.01f); // same ascent: the fallback draws at 1.6
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Text fit lists only characters no font has")
  {
    plUiPanel root;
    root.m_vAnchorMax = plVec2(1.0f);
    // "続け": the fallback has the first, nobody has the second
    AddText(root, "\xE7\xB6\x9A\xE3\x81\x91", hFont, false);

    plUiLayoutContext context;
    context.m_bWaitForFonts = true;
    plDynamicArray<plUiTextFitIssue> issues;
    plUiTextFit::Analyze(&root, plRectFloat(0, 0, 800, 600), context, issues);

    PL_TEST_BOOL(!issues.IsEmpty());
    PL_TEST_BOOL(issues[0].m_Kind == plUiTextFitIssue::Kind::MissingGlyphs);
    PL_TEST_INT(issues[0].m_MissingGlyphs.GetCount(), 1);
    PL_TEST_INT(issues[0].m_MissingGlyphs[0], 0x3051);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Markup problems reach the Text fit report")
  {
    plUiPanel root;
    root.m_vAnchorMax = plVec2(1.0f);
    AddText(root, "<bogus>x", plGameUiTestCreateFont("GameUiTestFont"), true);

    plUiLayoutContext context;
    context.m_bWaitForFonts = true;
    plDynamicArray<plUiTextFitIssue> issues;
    plUiTextFit::Analyze(&root, plRectFloat(0, 0, 800, 600), context, issues);

    bool bFound = false;
    for (const plUiTextFitIssue& issue : issues)
      bFound |= issue.m_Kind == plUiTextFitIssue::Kind::Markup && issue.m_sMessage.FindSubString("<bogus>") != nullptr;
    PL_TEST_BOOL(bFound);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Faces round-trip")
  {
    plUiFontFaces faces;
    faces.m_RuntimeFallbacks.PushBack(CreateCjkFont());
    faces.m_hBold = CreateCjkFont();
    plUiFontFaces::LanguageFace& face = faces.m_LanguageFaces.ExpandAndGetRef();
    face.m_sLanguage = "ja";
    face.m_hFont = CreateCjkFont();

    plDefaultMemoryStreamStorage storage;
    plMemoryStreamWriter writer(&storage);
    faces.Write(writer);

    plMemoryStreamReader reader(&storage);
    plUiFontFaces read;
    PL_TEST_BOOL(read.Read(reader).Succeeded());
    PL_TEST_INT(read.m_RuntimeFallbacks.GetCount(), 1);
    PL_TEST_BOOL(read.m_hBold == CreateCjkFont());
    PL_TEST_INT(read.m_LanguageFaces.GetCount(), 1);
    PL_TEST_STRING(read.m_LanguageFaces[0].m_sLanguage, "ja");

    // a stream without the block leaves the faces alone
    plDefaultMemoryStreamStorage empty;
    plMemoryStreamReader emptyReader(&empty);
    PL_TEST_BOOL(read.Read(emptyReader).Failed());
    PL_TEST_INT(read.m_RuntimeFallbacks.GetCount(), 1);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Language faces")
  {
    const plUiFontResourceHandle hCjk = CreateCjkFont();
    plUiFontResourceHandle hLatin = CreateFontWithFallback();
    {
      plResourceLock<plUiFontResource> pFont(hLatin, plResourceAcquireMode::BlockTillLoaded);
      plUiFontFaces faces = pFont->GetFaces();
      plUiFontFaces::LanguageFace& face = faces.m_LanguageFaces.ExpandAndGetRef();
      face.m_sLanguage = "ja";
      face.m_hFont = hCjk;
      pFont->SetFaces(faces);
    }

    PL_TEST_BOOL(plUiFontResource::ResolveLanguageFace(hLatin, "ja") == hCjk);
    PL_TEST_BOOL(plUiFontResource::ResolveLanguageFace(hLatin, "ja-JP") == hCjk);
    PL_TEST_BOOL(plUiFontResource::ResolveLanguageFace(hLatin, "de") == hLatin);
  }
}

PL_CREATE_SIMPLE_TEST(GameUiRichText, LiveTranslation)
{
  plUniquePtr<plTranslatorStorage> pOwned = PL_DEFAULT_NEW(plTranslatorStorage);
  plTranslatorStorage* pStorage = pOwned.Borrow();
  pStorage->StoreTranslation("Play {n}", plHashingUtils::StringHash("Menu.Play"), plTranslationUsage::Default);
  plTranslationLookup::AddTranslator(std::move(pOwned));

  plUiPanel root;
  plUiText* pText = AddText(root, "Menu.Play", plUiFontResourceHandle(), false);
  pText->m_bLocalized = true;
  {
    plUiTextArgument& argument = pText->m_Arguments.ExpandAndGetRef();
    argument.m_sName = "n";
    argument.m_Format = plUiTextArgumentFormat::Integer;
  }

  plDynamicArray<plGameUiAnimationClip*> clips;
  plSharedPtr<plBlackboard> pBoard = plBlackboard::Create();
  pBoard->SetEntryValue("n", 2);
  plHybridArray<plSharedPtr<plBlackboard>, 1> boards;
  boards.PushBack(pBoard);

  plUiBindingState binding;
  binding.SetBlackboards(boards);
  binding.SetDocument(&root, clips, 1);
  const plUiElementInstance none;

  PL_TEST_BLOCK(plTestBlock::Enabled, "The translation with its argument")
  {
    binding.Update(plTime::MakeZero(), none, none);
    PL_TEST_STRING(binding.GetResolved(pText)->m_sText, "Play 2");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Reloaded translations show without a new document")
  {
    pStorage->StoreTranslation("Spielen {n}", plHashingUtils::StringHash("Menu.Play"), plTranslationUsage::Default);
    plUiBindingState::NotifyTranslationsChanged();
    binding.Update(plTime::MakeZero(), none, none);
    PL_TEST_STRING(binding.GetResolved(pText)->m_sText, "Spielen 2");
  }

  PL_TEST_BOOL(plTranslationLookup::RemoveTranslator(pStorage).Succeeded());
}

PL_CREATE_SIMPLE_TEST(GameUiRichText, Arguments)
{
  plUiPanel root;
  plUiText* pScore = AddText(root, "Score: {score}", plUiFontResourceHandle(), false);
  {
    plUiTextArgument& argument = pScore->m_Arguments.ExpandAndGetRef();
    argument.m_sName = "score";
    argument.m_Format = plUiTextArgumentFormat::Integer;
  }

  plUiText* pTime = AddText(root, "{time} left, {done} done", plUiFontResourceHandle(), false);
  {
    plUiTextArgument& time = pTime->m_Arguments.ExpandAndGetRef();
    time.m_sName = "time";
    time.m_sBinding = "Round.Seconds";
    time.m_Format = plUiTextArgumentFormat::Time;

    plUiTextArgument& done = pTime->m_Arguments.ExpandAndGetRef();
    done.m_sName = "done";
    done.m_Format = plUiTextArgumentFormat::Percent;
    done.m_uiDecimals = 0;
  }

  plDynamicArray<plGameUiAnimationClip*> clips;
  plUiBindingState binding;
  plSharedPtr<plBlackboard> pBoard = plBlackboard::Create();
  plHybridArray<plSharedPtr<plBlackboard>, 1> boards;
  boards.PushBack(pBoard);
  binding.SetBlackboards(boards);
  binding.SetDocument(&root, clips, 1);

  const plUiElementInstance none;

  PL_TEST_BLOCK(plTestBlock::Enabled, "Values fill the placeholders")
  {
    pBoard->SetEntryValue("score", 1250.4);
    pBoard->SetEntryValue("Round.Seconds", 125.0f);
    pBoard->SetEntryValue("done", 0.75);
    binding.Update(plTime::MakeZero(), none, none);

    PL_TEST_STRING(binding.GetResolved(pScore)->m_sText, "Score: 1250");
    PL_TEST_STRING(binding.GetResolved(pTime)->m_sText, "2:05 left, 75% done");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "A changed value updates the text")
  {
    pBoard->SetEntryValue("score", 99);
    binding.Update(plTime::MakeZero(), none, none);
    PL_TEST_STRING(binding.GetResolved(pScore)->m_sText, "Score: 99");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Values are not substituted again and are escaped in rich text")
  {
    plUiPanel other;
    plUiText* pPlain = AddText(other, "{a} and {b}", plUiFontResourceHandle(), false);
    pPlain->m_Arguments.ExpandAndGetRef().m_sName = "a";
    pPlain->m_Arguments.ExpandAndGetRef().m_sName = "b";

    plUiText* pRich = AddText(other, "<b>{a}</b>", plUiFontResourceHandle(), true);
    pRich->m_Arguments.ExpandAndGetRef().m_sName = "a";

    plUiText* pLink = AddText(other, "<link=\"{c}\">go</link>", plUiFontResourceHandle(), true);
    pLink->m_Arguments.ExpandAndGetRef().m_sName = "c";

    plUiText* pStray = AddText(other, "Use { then {b}", plUiFontResourceHandle(), false);
    pStray->m_Arguments.ExpandAndGetRef().m_sName = "b";

    plUiBindingState state;
    state.SetBlackboards(boards);
    state.SetDocument(&other, clips, 1);
    pBoard->SetEntryValue("a", "{b}<i>");
    pBoard->SetEntryValue("b", "B");
    pBoard->SetEntryValue("c", "x\" y");
    state.Update(plTime::MakeZero(), none, none);

    PL_TEST_STRING(state.GetResolved(pPlain)->m_sText, "{b}<i> and B");
    PL_TEST_STRING(state.GetResolved(pRich)->m_sText, "<b>{b}&lt;i&gt;</b>");
    PL_TEST_STRING(state.GetResolved(pStray)->m_sText, "Use { then B");

    // a quote in the value stays inside the link id
    PL_TEST_STRING(state.GetResolved(pLink)->m_sText, "<link=\"x&quot; y\">go</link>");
    plUiRichTextDocument doc;
    plUiRichText::Parse(state.GetResolved(pLink)->m_sText, doc);
    PL_TEST_STRING(doc.m_Runs[0].m_Style.m_sLink, "x\" y");
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "A missing value keeps its placeholder and is reported")
  {
    plUiPanel other;
    plUiText* pText = AddText(other, "Hi {name}", plUiFontResourceHandle(), false);
    pText->m_Arguments.ExpandAndGetRef().m_sName = "name";

    plUiBindingState state;
    state.SetBlackboards(boards);
    state.SetDocument(&other, clips, 1);
    state.Update(plTime::MakeZero(), none, none);
    PL_TEST_STRING(state.GetResolved(pText)->m_sText, "Hi {name}");

    plUiLayoutContext context;
    context.m_pBindings = &state;
    plDynamicArray<plUiTextFitIssue> issues;
    plUiTextFit::Analyze(&other, plRectFloat(0, 0, 800, 600), context, issues);
    bool bFound = false;
    for (const plUiTextFitIssue& issue : issues)
      bFound |= issue.m_Kind == plUiTextFitIssue::Kind::Markup && issue.m_sMessage.FindSubString("{name}") != nullptr;
    PL_TEST_BOOL(bFound);
  }
}
