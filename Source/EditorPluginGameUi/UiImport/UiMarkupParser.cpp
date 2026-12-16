#include <EditorPluginGameUi/EditorPluginGameUiPCH.h>

#include <EditorPluginGameUi/UiImport/UiMarkupParser.h>

namespace
{
  bool IsVoidElement(plStringView sTag)
  {
    return sTag == "area" || sTag == "base" || sTag == "br" || sTag == "col" || sTag == "embed" ||
           sTag == "hr" || sTag == "img" || sTag == "input" || sTag == "link" || sTag == "meta" ||
           sTag == "source" || sTag == "track" || sTag == "wbr";
  }

  bool IsRawTextElement(plStringView sTag)
  {
    return sTag == "script" || sTag == "style";
  }

  bool IsNameChar(char c)
  {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == ':' || c == '.';
  }

  bool IsWhitespace(char c)
  {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
  }

  struct Parser
  {
    const char* m_szCur = nullptr;
    const char* m_szEnd = nullptr;
    bool m_bLenient = false;
    plUiImportReport* m_pReport = nullptr;
    plString m_sSourceName;

    bool AtEnd() const { return m_szCur >= m_szEnd; }

    void SkipWhitespace()
    {
      while (!AtEnd() && IsWhitespace(*m_szCur))
        ++m_szCur;
    }

    bool SkipUntil(const char* szNeedle)
    {
      const plUInt32 uiLen = plStringUtils::GetStringElementCount(szNeedle);
      while (m_szCur + uiLen <= m_szEnd)
      {
        if (plStringUtils::CompareN(m_szCur, szNeedle, uiLen) == 0)
        {
          m_szCur += uiLen;
          return true;
        }
        ++m_szCur;
      }
      m_szCur = m_szEnd;
      return false;
    }

    plStringView ReadName()
    {
      const char* szStart = m_szCur;
      while (!AtEnd() && IsNameChar(*m_szCur))
        ++m_szCur;
      return plStringView(szStart, m_szCur);
    }

    /// Parses the attribute list of a start tag; stops before '>' or '/>'.
    void ReadAttributes(plUiMarkupNode& ref_node)
    {
      while (true)
      {
        SkipWhitespace();

        if (AtEnd() || *m_szCur == '>' || *m_szCur == '/' || *m_szCur == '?')
          return;

        const plStringView sName = ReadName();
        if (sName.IsEmpty())
        {
          ++m_szCur; // stray character; skip to avoid an endless loop
          continue;
        }

        plUiMarkupNode::Attribute& attr = ref_node.m_Attributes.ExpandAndGetRef();
        attr.m_sName = sName;
        if (m_bLenient)
        {
          plStringBuilder sLower = sName;
          sLower.ToLower();
          attr.m_sName = sLower;
        }

        SkipWhitespace();

        if (AtEnd() || *m_szCur != '=')
          continue; // value-less attribute (e.g. "checked")

        ++m_szCur; // '='
        SkipWhitespace();

        if (AtEnd())
          return;

        plStringView sRawValue;

        if (*m_szCur == '"' || *m_szCur == '\'')
        {
          const char cQuote = *m_szCur;
          ++m_szCur;
          const char* szStart = m_szCur;
          while (!AtEnd() && *m_szCur != cQuote)
            ++m_szCur;
          sRawValue = plStringView(szStart, m_szCur);
          if (!AtEnd())
            ++m_szCur; // closing quote
        }
        else if (m_bLenient)
        {
          const char* szStart = m_szCur;
          while (!AtEnd() && !IsWhitespace(*m_szCur) && *m_szCur != '>' && *m_szCur != '/')
            ++m_szCur;
          sRawValue = plStringView(szStart, m_szCur);
        }
        else
        {
          m_pReport->Warning(m_sSourceName, "Unquoted attribute value in XML input.");
          continue;
        }

        plStringBuilder sDecoded;
        plUiImportUtils::DecodeEntities(sRawValue, sDecoded);
        attr.m_sValue = sDecoded;
      }
    }

    void AppendText(plUiMarkupNode& ref_node, plStringView sRaw)
    {
      plStringBuilder sDecoded;
      plUiImportUtils::DecodeEntities(sRaw, sDecoded);
      ref_node.m_sInlineText.Append(sDecoded.GetView());

      if (m_bLenient)
      {
        // collapse whitespace runs, drop pure-whitespace segments
        plStringBuilder sCollapsed;
        bool bLastWasSpace = true;
        for (auto it = sDecoded.GetIteratorFront(); it.IsValid(); ++it)
        {
          const plUInt32 c = it.GetCharacter();
          if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
          {
            if (!bLastWasSpace)
              sCollapsed.Append(" ");
            bLastWasSpace = true;
          }
          else
          {
            sCollapsed.Append(c);
            bLastWasSpace = false;
          }
        }
        sCollapsed.Trim(" ");

        if (sCollapsed.IsEmpty())
          return;

        if (!ref_node.m_sText.IsEmpty() && !ref_node.m_sText.EndsWith("\n"))
          ref_node.m_sText.Append(" ");
        ref_node.m_sText.Append(sCollapsed.GetView());
      }
      else
      {
        ref_node.m_sText.Append(sDecoded.GetView());
      }
    }

    void Run(plUiMarkupNode& ref_root)
    {
      plHybridArray<plUiMarkupNode*, 16> stack;
      stack.PushBack(&ref_root);

      while (!AtEnd())
      {
        if (*m_szCur != '<')
        {
          const char* szStart = m_szCur;
          while (!AtEnd() && *m_szCur != '<')
            ++m_szCur;
          AppendText(*stack.PeekBack(), plStringView(szStart, m_szCur));
          continue;
        }

        // '<' ...
        if (m_szCur + 4 <= m_szEnd && plStringUtils::CompareN(m_szCur, "<!--", 4) == 0)
        {
          m_szCur += 4;
          SkipUntil("-->");
          continue;
        }

        if (m_szCur + 9 <= m_szEnd && plStringUtils::CompareN(m_szCur, "<![CDATA[", 9) == 0)
        {
          m_szCur += 9;
          const char* szStart = m_szCur;
          const char* szTextEnd = m_szCur;
          if (SkipUntil("]]>"))
            szTextEnd = m_szCur - 3;
          else
            szTextEnd = m_szEnd;
          stack.PeekBack()->m_sText.Append(plStringView(szStart, szTextEnd));
          stack.PeekBack()->m_sInlineText.Append(plStringView(szStart, szTextEnd));
          continue;
        }

        if (m_szCur + 2 <= m_szEnd && (m_szCur[1] == '!' || m_szCur[1] == '?'))
        {
          // doctype / processing instruction
          ++m_szCur;
          SkipUntil(">");
          continue;
        }

        if (m_szCur + 2 <= m_szEnd && m_szCur[1] == '/')
        {
          // end tag
          m_szCur += 2;
          plStringBuilder sTag = ReadName();
          if (m_bLenient)
            sTag.ToLower();
          SkipUntil(">");

          // find the matching element on the stack (never pop the synthetic root)
          plInt32 iMatch = -1;
          for (plInt32 i = static_cast<plInt32>(stack.GetCount()) - 1; i >= 1; --i)
          {
            if (stack[i]->m_sTag == sTag.GetView())
            {
              iMatch = i;
              break;
            }
          }

          if (iMatch < 0)
          {
            if (!m_bLenient)
            {
              plStringBuilder sMsg;
              sMsg.SetFormat("Mismatched end tag </{}> ignored.", sTag);
              m_pReport->Warning(m_sSourceName, sMsg);
            }
            continue;
          }

          if (!m_bLenient && iMatch != static_cast<plInt32>(stack.GetCount()) - 1)
          {
            plStringBuilder sMsg;
            sMsg.SetFormat("End tag </{}> closes {} unclosed inner element(s).", sTag, stack.GetCount() - 1 - iMatch);
            m_pReport->Warning(m_sSourceName, sMsg);
          }

          stack.SetCount(static_cast<plUInt32>(iMatch));
          continue;
        }

        // start tag
        ++m_szCur; // '<'
        plStringBuilder sTag = ReadName();
        if (sTag.IsEmpty())
        {
          // stray '<' in text
          AppendText(*stack.PeekBack(), "<");
          continue;
        }

        if (m_bLenient)
          sTag.ToLower();

        plUiMarkupNode* pNode = PL_DEFAULT_NEW(plUiMarkupNode);
        pNode->m_sTag = sTag;
        pNode->m_pParent = stack.PeekBack();
        pNode->m_uiParentTextOffset = stack.PeekBack()->m_sText.GetElementCount();
        pNode->m_uiParentInlineOffset = stack.PeekBack()->m_sInlineText.GetElementCount();
        stack.PeekBack()->m_Children.PushBack(pNode);

        ReadAttributes(*pNode);

        bool bSelfClosing = false;
        SkipWhitespace();
        if (!AtEnd() && *m_szCur == '/')
        {
          bSelfClosing = true;
          ++m_szCur;
        }
        if (!AtEnd() && *m_szCur == '?') // xml declaration remnant safety
          ++m_szCur;
        if (!AtEnd() && *m_szCur == '>')
          ++m_szCur;

        if (m_bLenient && sTag == "br")
        {
          // Preserve an explicit HTML line break in the parent's gathered direct text.
          // Without this, "NULL<br>SECTOR" became "NULL SECTOR" during import.
          stack.PeekBack()->m_sText.Append("\n");
        }

        if (bSelfClosing || (m_bLenient && IsVoidElement(sTag)))
          continue;

        if (m_bLenient && IsRawTextElement(sTag))
        {
          // raw text until the matching close tag
          plStringBuilder sClose;
          sClose.SetFormat("</{}", sTag);

          const char* szStart = m_szCur;
          const char* szTextEnd = m_szEnd;

          while (m_szCur < m_szEnd)
          {
            if (*m_szCur == '<' && m_szCur + sClose.GetElementCount() <= m_szEnd &&
                plStringUtils::CompareN_NoCase(m_szCur, sClose.GetData(), sClose.GetElementCount()) == 0)
            {
              szTextEnd = m_szCur;
              m_szCur += sClose.GetElementCount();
              SkipUntil(">");
              break;
            }
            ++m_szCur;
          }

          pNode->m_sText.Append(plStringView(szStart, szTextEnd));
          continue;
        }

        stack.PushBack(pNode);
      }

      if (stack.GetCount() > 1 && !m_bLenient)
      {
        plStringBuilder sMsg;
        sMsg.SetFormat("{} element(s) were not closed at end of input.", stack.GetCount() - 1);
        m_pReport->Warning(m_sSourceName, sMsg);
      }
    }
  };
} // namespace

plUniquePtr<plUiMarkupNode> plUiMarkupParser::Parse(plStringView sContent, bool bLenientHtml, plUiImportReport& ref_report, plStringView sSourceName)
{
  plUniquePtr<plUiMarkupNode> pRoot = PL_DEFAULT_NEW(plUiMarkupNode);
  pRoot->m_sTag = "#root";

  // skip a UTF-8 BOM. NOTE: byte-based, NOT plStringView::Shrink - the BOM is ONE character
  // (U+FEFF), so Shrink(3, 0) would eat the BOM plus the first two real characters.
  if (sContent.GetElementCount() >= 3)
  {
    const plUInt8* szBytes = reinterpret_cast<const plUInt8*>(sContent.GetStartPointer());
    if (szBytes[0] == 0xEF && szBytes[1] == 0xBB && szBytes[2] == 0xBF)
      sContent = plStringView(sContent.GetStartPointer() + 3, sContent.GetEndPointer());
  }

  Parser parser;
  parser.m_szCur = sContent.GetStartPointer();
  parser.m_szEnd = sContent.GetEndPointer();
  parser.m_bLenient = bLenientHtml;
  parser.m_pReport = &ref_report;
  parser.m_sSourceName = sSourceName;
  parser.Run(*pRoot);

  return pRoot;
}

namespace
{
  enum class InlineKind
  {
    NotInline,
    Plain, ///< its text, no tag (span without colour, Run, small)
    Bold,
    Italic,
    Underline,
    Strike,
    Link,
    LineBreak,
  };

  InlineKind GetInlineKind(const plUiMarkupNode& node)
  {
    const plStringView sTag = node.GetLocalTag();

    if (sTag.IsEqual_NoCase("b") || sTag.IsEqual_NoCase("strong") || sTag == "Bold")
      return InlineKind::Bold;
    if (sTag.IsEqual_NoCase("i") || sTag.IsEqual_NoCase("em") || sTag == "Italic")
      return InlineKind::Italic;
    if (sTag.IsEqual_NoCase("u") || sTag == "Underline")
      return InlineKind::Underline;
    if (sTag.IsEqual_NoCase("s") || sTag.IsEqual_NoCase("del") || sTag.IsEqual_NoCase("strike"))
      return InlineKind::Strike;
    if (sTag.IsEqual_NoCase("a") || sTag == "Hyperlink")
      return InlineKind::Link;
    if (sTag.IsEqual_NoCase("br") || sTag == "LineBreak")
      return InlineKind::LineBreak;
    if (sTag.IsEqual_NoCase("span") || sTag.IsEqual_NoCase("small") || sTag == "Run" || sTag == "Span")
      return InlineKind::Plain;
    return InlineKind::NotInline;
  }

  /// "#rrggbb" from an inline CSS "color: ..." or a XAML Foreground="#..."; empty when there is none in hex.
  plStringView FindInlineColor(const plUiMarkupNode& node)
  {
    plStringView sValue = node.GetAttribute("Foreground");
    if (sValue.IsEmpty())
    {
      const plStringView sStyle = node.GetAttribute("style");
      const char* szColor = sStyle.FindSubString_NoCase("color");
      if (szColor == nullptr)
        return {};
      // not background-color
      if (szColor > sStyle.GetStartPointer() && szColor[-1] == '-')
        return {};

      const char* szValue = plStringUtils::FindSubString(szColor, ":", sStyle.GetEndPointer());
      if (szValue == nullptr)
        return {};
      ++szValue;
      const char* szEnd = plStringUtils::FindSubString(szValue, ";", sStyle.GetEndPointer());
      sValue = plStringView(szValue, szEnd != nullptr ? szEnd : sStyle.GetEndPointer());
    }

    sValue.Trim(" \t");
    return sValue.StartsWith("#") ? sValue : plStringView();
  }

  /// Writes inline text with whitespace collapsed across element boundaries: a run of spaces, tabs and newlines in the
  /// source becomes one space, none at the start of a line. A pending space goes before an opening tag and after a
  /// closing one, so a style or a link never starts or ends with it.
  struct InlineWriter
  {
    plStringBuilder& m_sOut;
    bool m_bMarkup = true;
    bool m_bAnyTag = false;
    bool m_bLineStart = true;
    bool m_bPendingSpace = false;
    bool m_bSpaceWritten = false; ///< the last thing written is a space (tags aside): more whitespace adds none

    void FlushSpace()
    {
      if (m_bPendingSpace)
      {
        m_sOut.Append(" ");
        m_bSpaceWritten = true;
      }
      m_bPendingSpace = false;
    }

    void Text(plStringView sText)
    {
      for (auto it = sText.GetIteratorFront(); it.IsValid(); ++it)
      {
        const plUInt32 c = it.GetCharacter();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
        {
          m_bPendingSpace = !m_bLineStart && !m_bSpaceWritten;
          continue;
        }

        FlushSpace();
        m_bLineStart = false;
        m_bSpaceWritten = false;

        if (m_bMarkup && c == '<')
          m_sOut.Append("&lt;");
        else if (m_bMarkup && c == '>')
          m_sOut.Append("&gt;");
        else if (m_bMarkup && c == '&')
          m_sOut.Append("&amp;");
        else
          m_sOut.Append(c);
      }
    }

    void LineBreak()
    {
      m_sOut.Append("\n");
      m_bPendingSpace = false;
      m_bSpaceWritten = false;
      m_bLineStart = true;
    }

    void Open(plStringView sTag)
    {
      if (sTag.IsEmpty())
        return;
      m_bAnyTag = true;
      if (!m_bMarkup)
        return;
      FlushSpace();
      m_sOut.Append(sTag);
    }

    void Close(plStringView sTag)
    {
      if (m_bMarkup)
        m_sOut.Append(sTag);
    }
  };

  bool BuildInline(const plUiMarkupNode& node, InlineWriter& ref_writer)
  {
    // XAML Run and TextBlock keep their text in a Text attribute
    plStringView sOwnText = node.m_sInlineText.GetView();
    if (sOwnText.IsEmpty() && node.m_Children.IsEmpty())
      sOwnText = node.GetAttribute("Text");

    plUInt32 uiConsumed = 0;

    auto appendOwn = [&](plUInt32 uiUntil)
    {
      uiUntil = plMath::Min(uiUntil, sOwnText.GetElementCount());
      if (uiUntil <= uiConsumed)
        return;
      ref_writer.Text(plStringView(sOwnText.GetStartPointer() + uiConsumed, sOwnText.GetStartPointer() + uiUntil));
      uiConsumed = uiUntil;
    };

    for (const plUiMarkupNode* pChild : node.m_Children)
    {
      const InlineKind kind = GetInlineKind(*pChild);
      if (kind == InlineKind::NotInline)
        return false;

      appendOwn(pChild->m_uiParentInlineOffset);

      if (kind == InlineKind::LineBreak)
      {
        ref_writer.LineBreak();
        continue;
      }

      plStringBuilder sOpen;
      plStringBuilder sClose;
      switch (kind)
      {
        case InlineKind::Bold:
          sOpen = "<b>";
          sClose = "</b>";
          break;
        case InlineKind::Italic:
          sOpen = "<i>";
          sClose = "</i>";
          break;
        case InlineKind::Underline:
          sOpen = "<u>";
          sClose = "</u>";
          break;
        case InlineKind::Strike:
          sOpen = "<s>";
          sClose = "</s>";
          break;
        case InlineKind::Link:
        {
          plStringView sTarget = pChild->GetAttribute("href");
          if (sTarget.IsEmpty())
            sTarget = pChild->GetAttribute("NavigateUri");
          if (sTarget.StartsWith("#"))
            sTarget.Shrink(1, 0);
          sOpen.Set("<link=\"", sTarget, "\"><u>");
          sClose = "</u></link>";
          break;
        }
        default:
          break;
      }

      const plStringView sColor = FindInlineColor(*pChild);
      if (!sColor.IsEmpty())
      {
        sOpen.Prepend("<color=", sColor, ">");
        sClose.Append("</color>");
      }

      ref_writer.Open(sOpen);

      if (!BuildInline(*pChild, ref_writer))
        return false;

      ref_writer.Close(sClose);
    }

    appendOwn(sOwnText.GetElementCount());
    return true;
  }
} // namespace

bool plUiBuildInlineMarkup(const plUiMarkupNode& node, plStringBuilder& out_sText, bool& out_bRich)
{
  out_sText.Clear();
  out_bRich = false;
  if (node.m_Children.IsEmpty())
    return false;

  InlineWriter markup{out_sText};
  if (!BuildInline(node, markup))
  {
    out_sText.Clear();
    return false;
  }

  if (markup.m_bAnyTag)
  {
    out_bRich = true;
    return true;
  }

  // nothing needs markup: the same text without escaping
  out_sText.Clear();
  InlineWriter plain{out_sText};
  plain.m_bMarkup = false;
  BuildInline(node, plain);
  return true;
}
