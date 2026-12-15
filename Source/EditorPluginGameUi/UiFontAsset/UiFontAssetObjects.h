#pragma once

#include <Foundation/Reflection/Reflection.h>

/// The UI Font a language draws with instead (a Japanese face while the game runs in Japanese).
struct plUiFontLanguageFace
{
  plString m_sLanguage; ///< "ja", "zh-Hans"; "ja" also matches "ja-JP"
  plString m_sFont;     ///< a UI Font asset

  bool operator==(const plUiFontLanguageFace& rhs) const { return m_sLanguage == rhs.m_sLanguage && m_sFont == rhs.m_sFont; }
};

PL_DECLARE_REFLECTABLE_TYPE(PL_NO_LINKAGE, plUiFontLanguageFace);

class plUiFontAssetProperties : public plReflectedClass
{
  PL_ADD_DYNAMIC_REFLECTION(plUiFontAssetProperties, plReflectedClass);

public:
  plUiFontAssetProperties();
  ~plUiFontAssetProperties();

  plString m_sFontFile;
  plUInt32 m_uiBaseSize = 48;

  /// Font files that draw the characters the font file has no glyph for, tried in order (a CJK face behind a Latin
  /// one). Their glyphs are baked into the same atlas.
  plDynamicArray<plString> m_FallbackFonts;

  bool m_bLatin = true;          ///< U+0020 - U+007E
  bool m_bLatinExtended = false; ///< U+00A0 - U+017F
  bool m_bCyrillic = false;      ///< U+0400 - U+04FF
  bool m_bGreek = false;         ///< U+0370 - U+03FF

  /// Bakes every character the project's string tables use (<project>/Localization), so translated texts draw without
  /// listing their characters.
  bool m_bStringTableCharacters = true;

  plString m_sCustomCharacters; ///< any additional characters to bake

  /// UI Fonts tried at runtime, in order, for characters this font has no glyph for (texts that only a few players
  /// see in a script this font lacks, without baking it into this atlas).
  plDynamicArray<plString> m_RuntimeFallbacks;

  /// Real faces for <b>, <i> and both; without one, rich text draws faux bold or italic.
  plString m_sBoldFace;
  plString m_sItalicFace;
  plString m_sBoldItalicFace;

  /// Per-language replacements of this font.
  plDynamicArray<plUiFontLanguageFace> m_LanguageFaces;
};
