#include "Markdown.h"

#include <md4c.h>

#include <cstdint>
#include <cstdlib>

#include "Latin1.h"

namespace ClaudeChat::Md
{
  namespace
  {
    struct ListState
    {
      bool ordered = false;
      int next = 0;
    };

    void AppendUtf8(std::string& out, std::uint32_t cp)
    {
      if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
      if (cp < 0x80) {
        out += static_cast<char>(cp);
      } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      }
    }

    // Decodes &amp; &lt; &gt; &quot; &apos; &nbsp; and numeric entities; anything else passes through.
    std::string DecodeEntity(std::string_view e)
    {
      if (e == "&amp;") return "&";
      if (e == "&lt;") return "<";
      if (e == "&gt;") return ">";
      if (e == "&quot;") return "\"";
      if (e == "&apos;") return "'";
      if (e == "&nbsp;") return " ";
      if (e.size() > 3 && e[1] == '#' && e.back() == ';') {
        const bool hex = e[2] == 'x' || e[2] == 'X';
        const std::string digits(e.substr(hex ? 3 : 2, e.size() - (hex ? 4 : 3)));
        if (!digits.empty() && digits.size() <= 8) {
          char* end = nullptr;
          const unsigned long v = std::strtoul(digits.c_str(), &end, hex ? 16 : 10);
          if (end && *end == '\0') {
            std::string out;
            AppendUtf8(out, static_cast<std::uint32_t>(v));
            return out;
          }
        }
      }
      return std::string(e);
    }

    struct State
    {
      Document doc;
      int bold = 0, italic = 0, strike = 0, code = 0, link = 0;
      int quote = 0;
      std::vector<ListState> lists;
      int cur = -1;         // index of the block that takes text, or -1
      bool liFresh = false; // the current ListItem has not taken a paragraph yet
      int tableIdx = -1;
      bool inCell = false;
      bool inCode = false;
      bool inHeading = false;

      Block& Push(BlockKind kind)
      {
        doc.blocks.emplace_back();
        Block& b = doc.blocks.back();
        b.kind = kind;
        b.quoteDepth = quote;
        return b;
      }

      int ListDepth() const { return static_cast<int>(lists.size()); }

      std::vector<Span>* Target()
      {
        if (inCell && tableIdx >= 0) {
          auto& rows = doc.blocks[tableIdx].rows;
          if (!rows.empty() && !rows.back().empty()) return &rows.back().back().spans;
          return nullptr;
        }
        if (cur < 0) {
          Block& b = Push(BlockKind::Paragraph);
          b.listDepth = ListDepth();
          cur = static_cast<int>(doc.blocks.size()) - 1;
        }
        return &doc.blocks[cur].spans;
      }

      void AddText(std::string_view raw)
      {
        const std::string t = ToLatin1(raw); // what had to wait for the parse
        if (t.empty()) return;
        if (inCode) {
          if (cur >= 0) doc.blocks[cur].code.append(t);
          return;
        }
        auto* spans = Target();
        if (!spans) return;
        if (!spans->empty()) {
          Span& l = spans->back();
          if (l.bold == (bold > 0) && l.italic == (italic > 0) && l.strike == (strike > 0) && l.code == (code > 0) &&
              l.link == (link > 0)) {
            l.text.append(t);
            return;
          }
        }
        Span s;
        s.text = t;
        s.bold = bold > 0;
        s.italic = italic > 0;
        s.strike = strike > 0;
        s.code = code > 0;
        s.link = link > 0;
        spans->push_back(std::move(s));
      }
    };

    int EnterBlockImpl(MD_BLOCKTYPE type, void* detail, void* user)
    {
      auto& st = *static_cast<State*>(user);
      switch (type) {
      case MD_BLOCK_QUOTE:
        ++st.quote;
        break;
      case MD_BLOCK_UL:
        st.lists.push_back({ false, 0 });
        break;
      case MD_BLOCK_OL:
        st.lists.push_back({ true, static_cast<int>(static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start) });
        break;
      case MD_BLOCK_LI: {
        auto* d = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
        Block& b = st.Push(BlockKind::ListItem);
        b.listDepth = st.ListDepth();
        if (!st.lists.empty()) {
          b.ordered = st.lists.back().ordered;
          if (b.ordered) b.number = st.lists.back().next++;
        }
        if (d->is_task) {
          b.task = true;
          b.taskChecked = d->task_mark == 'x' || d->task_mark == 'X';
        }
        st.cur = static_cast<int>(st.doc.blocks.size()) - 1;
        st.liFresh = true;
        break;
      }
      case MD_BLOCK_HR: {
        Block& b = st.Push(BlockKind::Rule);
        b.listDepth = st.ListDepth();
        st.cur = -1;
        break;
      }
      case MD_BLOCK_H: {
        Block& b = st.Push(BlockKind::Heading);
        b.headingLevel = static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level);
        b.listDepth = st.ListDepth();
        st.cur = static_cast<int>(st.doc.blocks.size()) - 1;
        st.liFresh = false;
        break;
      }
      case MD_BLOCK_CODE: {
        Block& b = st.Push(BlockKind::CodeBlock);
        b.listDepth = st.ListDepth();
        st.cur = static_cast<int>(st.doc.blocks.size()) - 1;
        st.inCode = true;
        st.liFresh = false;
        break;
      }
      case MD_BLOCK_P:
        if (st.liFresh && st.cur >= 0 && st.doc.blocks[st.cur].kind == BlockKind::ListItem) {
          st.liFresh = false; // the first paragraph of an item is the item's own text
        } else {
          Block& b = st.Push(BlockKind::Paragraph);
          b.listDepth = st.ListDepth();
          st.cur = static_cast<int>(st.doc.blocks.size()) - 1;
        }
        break;
      case MD_BLOCK_TABLE: {
        Block& b = st.Push(BlockKind::Table);
        b.listDepth = st.ListDepth();
        st.tableIdx = static_cast<int>(st.doc.blocks.size()) - 1;
        st.cur = -1;
        st.liFresh = false;
        break;
      }
      case MD_BLOCK_TR:
        if (st.tableIdx >= 0) st.doc.blocks[st.tableIdx].rows.emplace_back();
        break;
      case MD_BLOCK_TH:
      case MD_BLOCK_TD:
        if (st.tableIdx >= 0) {
          auto& rows = st.doc.blocks[st.tableIdx].rows;
          if (rows.empty()) rows.emplace_back();
          rows.back().emplace_back();
          st.inCell = true;
        }
        break;
      default:
        break;
      }
      return 0;
    }

    int LeaveBlockImpl(MD_BLOCKTYPE type, void*, void* user)
    {
      auto& st = *static_cast<State*>(user);
      switch (type) {
      case MD_BLOCK_QUOTE:
        if (st.quote > 0) --st.quote;
        st.cur = -1;
        break;
      case MD_BLOCK_UL:
      case MD_BLOCK_OL:
        if (!st.lists.empty()) st.lists.pop_back();
        st.cur = -1;
        break;
      case MD_BLOCK_LI:
        st.cur = -1;
        st.liFresh = false;
        break;
      case MD_BLOCK_CODE: {
        st.inCode = false;
        if (st.cur >= 0) {
          std::string& c = st.doc.blocks[st.cur].code;
          if (!c.empty() && c.back() == '\n') c.pop_back();
        }
        st.cur = -1;
        break;
      }
      case MD_BLOCK_TH:
      case MD_BLOCK_TD:
        st.inCell = false;
        break;
      case MD_BLOCK_TABLE:
        st.tableIdx = -1;
        st.inCell = false;
        break;
      case MD_BLOCK_P:
      case MD_BLOCK_H:
        st.cur = -1;
        break;
      default:
        break;
      }
      return 0;
    }

    int Style(MD_SPANTYPE type, State& st, int delta)
    {
      switch (type) {
      case MD_SPAN_STRONG:
        st.bold += delta;
        break;
      case MD_SPAN_EM:
        st.italic += delta;
        break;
      case MD_SPAN_DEL:
        st.strike += delta;
        break;
      case MD_SPAN_CODE:
        st.code += delta;
        break;
      case MD_SPAN_A:
        st.link += delta;
        break;
      default:
        break;
      }
      return 0;
    }

    int TextImpl(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* user)
    {
      auto& st = *static_cast<State*>(user);
      const std::string_view t(text, size);
      switch (type) {
      case MD_TEXT_SOFTBR:
        st.AddText(" ");
        break;
      case MD_TEXT_BR:
        st.AddText("\n");
        break;
      case MD_TEXT_NULLCHAR:
        st.AddText("\xEF\xBF\xBD");
        break;
      case MD_TEXT_ENTITY:
        st.AddText(DecodeEntity(t));
        break;
      default:
        st.AddText(t);
        break;
      }
      return 0;
    }
  }

  namespace
  {
    // md4c is C: an exception must not unwind through its frames. A failing callback returns -1,
    // which makes md_parse return non-zero and Parse return nullopt.
    template <class F>
    int Guard(F&& f) noexcept
    {
      try {
        return f();
      } catch (...) {
        return -1;
      }
    }

    int EnterBlock(MD_BLOCKTYPE t, void* d, void* u)
    {
      return Guard([&] { return EnterBlockImpl(t, d, u); });
    }
    int LeaveBlock(MD_BLOCKTYPE t, void* d, void* u)
    {
      return Guard([&] { return LeaveBlockImpl(t, d, u); });
    }
    int EnterSpan(MD_SPANTYPE t, void*, void* u)
    {
      return Guard([&] { return Style(t, *static_cast<State*>(u), 1); });
    }
    int LeaveSpan(MD_SPANTYPE t, void*, void* u)
    {
      return Guard([&] { return Style(t, *static_cast<State*>(u), -1); });
    }
    int Text(MD_TEXTTYPE t, const MD_CHAR* text, MD_SIZE size, void* u)
    {
      return Guard([&] { return TextImpl(t, text, size, u); });
    }
  }

  std::optional<Document> Parse(std::string_view markdown)
  {
    try {
      State st;
      MD_PARSER parser{};
      parser.abi_version = 0;
      parser.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_NOHTML;
      parser.enter_block = EnterBlock;
      parser.leave_block = LeaveBlock;
      parser.enter_span = EnterSpan;
      parser.leave_span = LeaveSpan;
      parser.text = Text;
      if (md_parse(markdown.data(), static_cast<MD_SIZE>(markdown.size()), &parser, &st) != 0) return std::nullopt;
      return std::move(st.doc);
    } catch (...) {
      return std::nullopt;
    }
  }
}
