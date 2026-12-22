#include "MarkdownView.h"

#include "Layout.h"
#include "Look.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ClaudeChat
{
  namespace
  {
    namespace im = ImGuiMCP;
    using Look::Face;

    constexpr std::size_t kFaceCount = static_cast<std::size_t>(Face::Mono) + 1;

    // Spacing, in multiples of the body face's size (32 px here), so it follows the font.
    constexpr float kLineGap = 0.2f;       // between the lines of one block (ImGui adds no leading)
    constexpr float kBlockGap = 0.55f;     // between blocks
    constexpr float kItemGap = 0.2f;       // between list items, and an item and its continuation
    constexpr float kHeadingGapBig = 1.0f; // above a level 1 or 2 heading
    constexpr float kHeadingGap = 0.8f;    // above a level 3 to 6 heading
    constexpr float kAfterHeadingGap = 0.3f;
    constexpr float kListIndent = 1.3f;   // per list depth; the marker sits in the last slot
    constexpr float kQuoteIndent = 0.8f;  // per quote depth, from the band's left edge
    constexpr float kQuotePad = 0.35f;    // the band beyond its text: above, below and right
    constexpr float kQuoteEdgeGap = 0.8f; // between a quote and a block outside it
    constexpr float kCodePadX = 0.45f;
    constexpr float kCodePadY = 0.35f;
    constexpr float kCodeRounding = 0.2f;
    constexpr float kChipPadX = 0.12f; // the inline-code chip beyond its run, into the spaces
    constexpr float kChipRounding = 0.15f;
    constexpr float kRuleHeight = 0.6f;
    constexpr float kCellPadX = 0.35f;
    constexpr float kCellPadY = 0.2f;
    constexpr float kMarkerX = 0.6f; // the bullet's centre, left of the text
    constexpr float kBulletRadius = 0.13f;
    constexpr float kTaskBox = 0.5f;
    constexpr float kNumberGap = 0.3f;      // between a list number and its text
    constexpr float kXHeightMiddle = 0.28f; // of the ascent: where a bullet sits above the baseline
    constexpr float kStrikeHeight = 0.28f;  // of the face's size: the strikethrough above the baseline
    constexpr int kMaxColumns = 64;

    // Faces that did not load fall back by colour (spec section 3): bold and headings brighter
    // than the text (Look::kBright), italic dimmer.
    using Look::kBright;

    constexpr im::ImU32 U32(const im::ImVec4& colour)
    {
      return Look::ToU32(colour);
    }

    struct FaceMetrics
    {
      bool known = false;
      bool inEffect = false; // the face pushed (it loaded); false: the text uses the current font
      float height = 0.0f;   // GetFontSize while it is current
      float ascent = 0.0f;   // the baseline below the top of a line in this face
    };

    struct DrawRun
    {
      std::string text;
      float x = 0.0f; // from the line's left
      float y = 0.0f; // from the line's top, so the runs share a baseline
      float width = 0.0f;
      float height = 0.0f;
      Face face = Face::Body;
      im::ImU32 colour = 0;
      bool chip = false; // inline code
      bool strike = false;
    };

    struct DrawLine
    {
      std::vector<DrawRun> runs;
      float height = 0.0f; // the tallest ascent plus the deepest descent of its runs
      float ascent = 0.0f; // the shared baseline below the line's top
    };

    struct TextBox
    {
      std::vector<DrawLine> lines;
      float height = 0.0f;
    };

    enum class Marker
    {
      None,
      Bullet,
      Circle,
      Number,
      TaskOpen,
      TaskDone
    };

    struct TableLayout
    {
      int columns = 0;
      float cellWidth = 0.0f;                  // the column width the cells were wrapped at
      std::vector<std::vector<TextBox>> cells; // [row][column], every row `columns` long
      float height = 0.0f;                     // estimated until drawn, then as ImGui laid it out
      bool measured = false;
    };

    struct BlockLayout
    {
      Md::BlockKind kind = Md::BlockKind::Paragraph;
      std::size_t source = 0; // index in the document's blocks
      float gap = 0.0f;       // space above
      float indent = 0.0f;    // the text's left, from the document's
      float height = 0.0f;    // without the gap
      bool quoted = false;
      TextBox text; // Paragraph, Heading, ListItem
      Marker marker = Marker::None;
      std::string number; // Marker::Number, "12."
      float numberWidth = 0.0f;
      std::vector<std::string> code; // CodeBlock lines
      TableLayout table;
    };
  }

  struct DocLayout
  {
    float width = 0.0f;
    float fontSize = 0.0f; // GetFontSize when Draw built it (the body face's size); part of the cache key
    std::size_t blockCount = 0;
    bool failed = false; // the build threw: draw the fallback text at this width
    float height = 0.0f;
    float body = 0.0f; // the body face's size, the unit of the spacing above
    std::array<FaceMetrics, kFaceCount> faces{};
    std::vector<BlockLayout> blocks;
  };

  namespace
  {
    // Keeps at most one face pushed, switching only when the face changes, so a run of measures or
    // draws in one face pushes it once. Pops what it pushed when released or destroyed.
    class FaceSwitcher
    {
    public:
      // Makes `face` current if it loaded; true if it is in effect (pushed).
      bool Use(Face face) noexcept
      {
        if (!scope_ || face != face_) {
          scope_.reset();
          scope_.emplace(face);
          face_ = face;
        }
        return scope_->pushed();
      }

      void Release() noexcept { scope_.reset(); }

    private:
      std::optional<Look::FaceScope> scope_;
      Face face_ = Face::Body;
    };

    class ColourScope
    {
    public:
      ColourScope(im::ImGuiCol index, const im::ImVec4& colour) noexcept { im::PushStyleColor(index, colour); }
      ~ColourScope() { im::PopStyleColor(1); }
      ColourScope(const ColourScope&) = delete;
      ColourScope& operator=(const ColourScope&) = delete;
    };

    class VarScope
    {
    public:
      VarScope(im::ImGuiStyleVar index, const im::ImVec2& value) noexcept { im::PushStyleVar(index, value); }
      ~VarScope() { im::PopStyleVar(1); }
      VarScope(const VarScope&) = delete;
      VarScope& operator=(const VarScope&) = delete;
    };

    class IdScope
    {
    public:
      explicit IdScope(int id) noexcept { im::PushID(id); }
      ~IdScope() { im::PopID(); }
      IdScope(const IdScope&) = delete;
      IdScope& operator=(const IdScope&) = delete;
    };

    class ClipScope
    {
    public:
      ClipScope(const im::ImVec2& min, const im::ImVec2& max) noexcept { im::PushClipRect(min, max, true); }
      ~ClipScope() { im::PopClipRect(); }
      ClipScope(const ClipScope&) = delete;
      ClipScope& operator=(const ClipScope&) = delete;
    };

    // The face a span is drawn in. Bold italic takes the bold face (there is no bold italic), and
    // a heading's face wins over bold and italic; inline code is mono everywhere.
    Face FaceOf(const Md::Span& span, int headingLevel, bool headerCell)
    {
      if (span.code) {
        return Face::Mono;
      }
      if (headingLevel == 1 || headingLevel == 2) {
        return Face::Heading;
      }
      if (headingLevel > 2 || headerCell || span.bold) {
        return Face::Bold;
      }
      return span.italic ? Face::Italic : Face::Body;
    }

    im::ImU32 ColourOf(const Md::Span& span, Face face, bool inEffect)
    {
      if (span.link) {
        return U32(Look::kLink);
      }
      if (!inEffect && (face == Face::Bold || face == Face::Heading)) {
        return U32(kBright);
      }
      if (!inEffect && face == Face::Italic) {
        return U32(Look::kDim);
      }
      return U32(Look::kText);
    }

    // The current font's baseline below the top of a line, in pixels at the current size. Reads
    // ImFont's FontSize and Ascent (ImGui 1.90.8's layout, as the framework header declares it).
    // Unknown: the bottom of the line, so runs bottom-align.
    float CurrentAscent(float size) noexcept
    {
      const im::ImFont* font = im::GetFont();
      if (font && font->FontSize > 0.0f && font->Ascent > 0.0f) {
        return std::clamp(font->Ascent * size / font->FontSize, 0.0f, size);
      }
      return size;
    }

    // Builds layouts. Measures with the faces pushed (CalcTextSize uses the current font), so it
    // runs inside our window. May throw (allocation); the caller catches.
    class Builder
    {
    public:
      explicit Builder(DocLayout& layout) :
        layout_(layout)
      {}

      const FaceMetrics& Metrics(Face face)
      {
        auto& m = layout_.faces[static_cast<std::size_t>(face)];
        if (!m.known) {
          m.inEffect = switcher_.Use(face);
          m.height = im::GetFontSize();
          m.ascent = CurrentAscent(m.height);
          m.known = true;
        }
        return m;
      }

      float Measure(Face face, std::string_view text)
      {
        if (text.empty()) {
          return 0.0f;
        }
        Metrics(face);
        switcher_.Use(face);
        return im::CalcTextSize(text.data(), text.data() + text.size(), false, -1.0f).x;
      }

      TextBox Wrap(const std::vector<Md::Span>& spans, float width, int headingLevel, bool headerCell)
      {
        const SpanMeasure measure = [&](const Md::Span& span, std::string_view text) {
          return Measure(FaceOf(span, headingLevel, headerCell), text);
        };
        auto lines = WrapSpans(spans, width, measure);
        TextBox box;
        box.lines.reserve(lines.size());
        for (auto& line : lines) {
          DrawLine out;
          float descent = 0.0f;
          for (auto& run : line.runs) {
            const auto& span = spans[run.span];
            const Face face = FaceOf(span, headingLevel, headerCell);
            const auto& m = Metrics(face);
            DrawRun r;
            r.text = std::move(run.text);
            r.x = run.x;
            r.width = run.width;
            r.height = m.height;
            r.face = face;
            r.colour = ColourOf(span, face, m.inEffect);
            r.chip = span.code;
            r.strike = span.strike;
            out.ascent = std::max(out.ascent, m.ascent);
            descent = std::max(descent, m.height - m.ascent);
            out.runs.push_back(std::move(r));
          }
          if (out.runs.empty()) { // an empty line ("\n\n")
            const auto& body = Metrics(Face::Body);
            out.ascent = body.ascent;
            descent = body.height - body.ascent;
          }
          out.height = out.ascent + descent;
          for (auto& r : out.runs) {
            r.y = out.ascent - layout_.faces[static_cast<std::size_t>(r.face)].ascent;
          }
          box.lines.push_back(std::move(out));
        }
        box.height = BoxHeight(box);
        return box;
      }

      float BoxHeight(const TextBox& box) const
      {
        float h = 0.0f;
        for (const auto& line : box.lines) {
          h += line.height;
        }
        if (box.lines.size() > 1) {
          h += static_cast<float>(box.lines.size() - 1) * kLineGap * layout_.body;
        }
        return h;
      }

      // Wraps every cell at cellWidth and estimates the table's height (ImGui's is read when drawn).
      void LayOutTable(TableLayout& table, const std::vector<std::vector<Md::Cell>>& rows, float cellWidth)
      {
        const float body = layout_.body;
        std::vector<std::vector<TextBox>> cells;
        cells.reserve(rows.size());
        float height = 1.0f; // the top border
        for (std::size_t r = 0; r < rows.size(); ++r) {
          std::vector<TextBox> row(static_cast<std::size_t>(table.columns));
          float rowHeight = body;
          for (std::size_t c = 0; c < row.size() && c < rows[r].size(); ++c) {
            row[c] = Wrap(rows[r][c].spans, cellWidth, 0, r == 0);
            rowHeight = std::max(rowHeight, row[c].height);
          }
          height += rowHeight + 2.0f * kCellPadY * body + 1.0f; // padding and the border below
          cells.push_back(std::move(row));
        }
        table.cells = std::move(cells);
        table.cellWidth = cellWidth;
        if (!table.measured) {
          table.height = height;
        }
      }

      void Release() noexcept { switcher_.Release(); }

    private:
      DocLayout& layout_;
      FaceSwitcher switcher_;
    };

    float GapBefore(const Md::Block* prev, const Md::Block& cur, float body)
    {
      if (!prev) {
        return cur.quoteDepth > 0 ? kQuotePad * body : 0.0f; // room for the band's top
      }
      if ((prev->quoteDepth > 0) != (cur.quoteDepth > 0)) {
        return kQuoteEdgeGap * body;
      }
      if (cur.kind == Md::BlockKind::Heading) {
        return (cur.headingLevel <= 2 ? kHeadingGapBig : kHeadingGap) * body;
      }
      if (prev->kind == Md::BlockKind::Heading) {
        return kAfterHeadingGap * body;
      }
      if (cur.listDepth > 0 && prev->listDepth > 0) {
        return kItemGap * body;
      }
      return kBlockGap * body;
    }

    std::vector<std::string> CodeLines(const std::string& code)
    {
      std::vector<std::string> lines;
      std::string line;
      for (const char c : code) {
        if (c == '\n') {
          lines.push_back(std::move(line));
          line.clear();
        } else if (c == '\t') {
          line.append(4, ' ');
        } else if (c != '\r') {
          line.push_back(c);
        }
      }
      lines.push_back(std::move(line));
      return lines;
    }

    std::shared_ptr<DocLayout> Build(const Md::Document& doc, float width)
    {
      auto layout = std::make_shared<DocLayout>();
      layout->width = width;
      layout->blockCount = doc.blocks.size();
      const float w = std::max(width, 1.0f);
      Builder builder{ *layout };
      const float body = std::max(builder.Metrics(Face::Body).height, 1.0f);
      layout->body = body;
      layout->blocks.reserve(doc.blocks.size());

      float total = 0.0f;
      for (std::size_t i = 0; i < doc.blocks.size(); ++i) {
        const auto& block = doc.blocks[i];
        BlockLayout out;
        out.kind = block.kind;
        out.source = i;
        out.quoted = block.quoteDepth > 0;
        out.gap = GapBefore(i > 0 ? &doc.blocks[i - 1] : nullptr, block, body);
        // Deep nesting never pushes the text past the pane: at most half the width is indent.
        out.indent = std::min(
            static_cast<float>(block.listDepth) * kListIndent * body + static_cast<float>(block.quoteDepth) * kQuoteIndent * body,
            w * 0.5f);
        const float right = out.quoted ? kQuotePad * body : 0.0f;
        const float textWidth = std::max(w - out.indent - right, 1.0f);

        switch (block.kind) {
        case Md::BlockKind::Paragraph:
          out.text = builder.Wrap(block.spans, textWidth, 0, false);
          out.height = out.text.height;
          break;
        case Md::BlockKind::Heading:
          out.text = builder.Wrap(block.spans, textWidth, std::clamp(block.headingLevel, 1, 6), false);
          out.height = out.text.height;
          break;
        case Md::BlockKind::ListItem:
          out.text = builder.Wrap(block.spans, textWidth, 0, false);
          // An item whose first block is a heading, code or a table is a bullet on its own line.
          out.height = out.text.lines.empty() ? builder.Metrics(Face::Body).height : out.text.height;
          if (block.task) {
            out.marker = block.taskChecked ? Marker::TaskDone : Marker::TaskOpen;
          } else if (block.ordered) {
            out.marker = Marker::Number;
            out.number = std::to_string(block.number) + ".";
            out.numberWidth = builder.Measure(Face::Body, out.number);
          } else {
            out.marker = block.listDepth <= 1 ? Marker::Bullet : Marker::Circle;
          }
          break;
        case Md::BlockKind::CodeBlock: {
          out.code = CodeLines(block.code);
          const float lineHeight = builder.Metrics(Face::Mono).height;
          const auto n = static_cast<float>(out.code.size());
          out.height = 2.0f * kCodePadY * body + n * lineHeight + (n - 1.0f) * kLineGap * body;
          break;
        }
        case Md::BlockKind::Rule:
          out.height = kRuleHeight * body;
          break;
        case Md::BlockKind::Table: {
          std::size_t columns = 0;
          for (const auto& row : block.rows) {
            columns = std::max(columns, row.size());
          }
          out.table.columns = static_cast<int>(std::min<std::size_t>(columns, kMaxColumns));
          if (out.table.columns > 0) {
            // A first guess at ImGui's column width (stretched equally, a cell padding each
            // side and a 1 px border between); Draw re-wraps at the width ImGui gives.
            const auto n = static_cast<float>(out.table.columns);
            const float avail = w - out.indent - right;
            const float cell = std::floor((avail - n * 2.0f * kCellPadX * body - (n + 1.0f)) / n) - 1.0f;
            builder.LayOutTable(out.table, block.rows, std::max(cell, 1.0f));
            out.height = out.table.height;
          }
          break;
        }
        }
        total += out.gap + out.height;
        layout->blocks.push_back(std::move(out));
      }
      if (!layout->blocks.empty() && layout->blocks.back().quoted) {
        total += kQuotePad * body; // the band's bottom
      }
      layout->height = total;
      builder.Release();
      return layout;
    }

    im::ImVec2 Floor(float x, float y)
    {
      return im::ImVec2{ std::floor(x), std::floor(y) };
    }

    // Draws a wrapped text box with its top-left at pos: chips first, then the text over them.
    void DrawBox(im::ImDrawList* list, const TextBox& box, im::ImVec2 pos, float body, FaceSwitcher& faces) noexcept
    {
      float top = pos.y;
      for (const auto& line : box.lines) {
        for (const auto& r : line.runs) {
          if (r.chip) {
            const float pad = kChipPadX * body;
            im::ImDrawListManager::AddRectFilled(list, im::ImVec2{ pos.x + r.x - pad, top + r.y },
                im::ImVec2{ pos.x + r.x + r.width + pad, top + r.y + r.height }, U32(Look::kBox), kChipRounding * body, 0);
          }
        }
        for (const auto& r : line.runs) {
          faces.Use(r.face);
          const char* begin = r.text.data();
          im::ImDrawListManager::AddText(list, Floor(pos.x + r.x, top + r.y), r.colour, begin, begin + r.text.size());
          if (r.strike) {
            const float y = std::floor(top + line.ascent - kStrikeHeight * r.height) + 0.5f;
            im::ImDrawListManager::AddLine(list, im::ImVec2{ pos.x + r.x, y }, im::ImVec2{ pos.x + r.x + r.width, y }, r.colour,
                std::max(1.0f, body / 20.0f));
          }
        }
        top += line.height + kLineGap * body;
      }
    }

    void DrawMarker(
        im::ImDrawList* list, const DocLayout& layout, const BlockLayout& block, im::ImVec2 textPos, FaceSwitcher& faces) noexcept
    {
      const float body = layout.body;
      const auto& bodyMetrics = layout.faces[static_cast<std::size_t>(Face::Body)];
      const float firstAscent = block.text.lines.empty() ? bodyMetrics.ascent : block.text.lines.front().ascent;
      const float baseline = textPos.y + firstAscent;
      const im::ImVec2 centre{ textPos.x - kMarkerX * body, baseline - kXHeightMiddle * bodyMetrics.ascent };
      const float radius = kBulletRadius * body;
      const auto text = U32(Look::kText);
      switch (block.marker) {
      case Marker::None:
        break;
      case Marker::Bullet:
        im::ImDrawListManager::AddCircleFilled(list, centre, radius, text, 0);
        break;
      case Marker::Circle:
        im::ImDrawListManager::AddCircle(list, centre, radius, text, 0, std::max(1.0f, body / 22.0f));
        break;
      case Marker::Number: {
        faces.Use(Face::Body);
        const char* begin = block.number.data();
        im::ImDrawListManager::AddText(list,
            Floor(textPos.x - kNumberGap * body - block.numberWidth, baseline - bodyMetrics.ascent), text, begin,
            begin + block.number.size());
        break;
      }
      case Marker::TaskOpen:
      case Marker::TaskDone: {
        const float half = kTaskBox * body * 0.5f;
        im::ImDrawListManager::AddRectFilled(list, im::ImVec2{ centre.x - half, centre.y - half },
            im::ImVec2{ centre.x + half, centre.y + half }, U32(Look::kBox), kChipRounding * body, 0);
        if (block.marker == Marker::TaskDone) {
          const float inner = half * 0.5f;
          im::ImDrawListManager::AddRectFilled(list, im::ImVec2{ centre.x - inner, centre.y - inner },
              im::ImVec2{ centre.x + inner, centre.y + inner }, text, kChipRounding * body * 0.5f, 0);
        }
        break;
      }
      }
    }

    void DrawCode(im::ImDrawList* list, const DocLayout& layout, const BlockLayout& block, im::ImVec2 min, im::ImVec2 max,
        FaceSwitcher& faces) noexcept
    {
      const float body = layout.body;
      im::ImDrawListManager::AddRectFilled(list, min, max, U32(Look::kPanel), kCodeRounding * body, 0);
      const float padX = kCodePadX * body;
      // Long lines are clipped at the panel's padding, not wrapped.
      const ClipScope clip{ im::ImVec2{ min.x + padX, min.y }, im::ImVec2{ max.x - padX, max.y } };
      faces.Use(Face::Mono);
      const float lineHeight = layout.faces[static_cast<std::size_t>(Face::Mono)].height;
      float y = min.y + kCodePadY * body;
      for (const auto& line : block.code) {
        if (!line.empty()) {
          const char* begin = line.data();
          im::ImDrawListManager::AddText(list, Floor(min.x + padX, y), U32(Look::kText), begin, begin + line.size());
        }
        y += lineHeight + kLineGap * body;
      }
    }

    // The table at pos, availWidth wide. Returns its height as ImGui laid it out.
    float DrawTable(DocLayout& layout, BlockLayout& block, const Md::Document& doc, im::ImVec2 pos, float availWidth) noexcept
    {
      auto& table = block.table;
      if (table.columns <= 0) {
        return 0.0f;
      }
      if (table.measured && !im::IsRectVisible(pos, im::ImVec2{ pos.x + availWidth, pos.y + table.height })) {
        return table.height;
      }
      const float body = layout.body;
      const ColourScope strong{ im::ImGuiCol_TableBorderStrong, Look::kBox };
      const ColourScope light{ im::ImGuiCol_TableBorderLight, Look::kBox };
      const VarScope padding{ im::ImGuiStyleVar_CellPadding, im::ImVec2{ kCellPadX * body, kCellPadY * body } };
      const IdScope id{ static_cast<int>(block.source) };
      im::SetCursorScreenPos(pos);
      const im::ImGuiTableFlags flags = im::ImGuiTableFlags_Borders | im::ImGuiTableFlags_SizingStretchSame;
      if (!im::BeginTable("##md", table.columns, flags, im::ImVec2{ availWidth, 0.0f }, 0.0f)) {
        return table.height;
      }
      bool widthChecked = false;
      for (std::size_t r = 0; r < table.cells.size(); ++r) {
        im::TableNextRow(0, 0.0f);
        for (std::size_t c = 0; c < static_cast<std::size_t>(table.columns); ++c) {
          if (!im::TableNextColumn()) {
            continue;
          }
          if (!widthChecked) {
            widthChecked = true;
            // The column width ImGui gives (columns stretch equally; a pixel spare for its
            // rounding). Re-wrap the cells at it if the guess was off.
            const float cell = std::floor(im::GetContentRegionAvail().x) - 1.0f;
            if (cell >= 1.0f && std::fabs(cell - table.cellWidth) >= 0.5f) {
              try {
                Builder builder{ layout };
                builder.LayOutTable(table, doc.blocks[block.source].rows, cell);
              } catch (...) {
                // Keep the cells as they were; the cell clips them.
              }
            }
          }
          FaceSwitcher faces;
          const auto& box = table.cells[r][c];
          DrawBox(im::GetWindowDrawList(), box, im::GetCursorScreenPos(), body, faces);
          faces.Release();
          im::Dummy(im::ImVec2{ 0.0f, std::max(box.height, body) });
        }
      }
      im::EndTable();
      table.height = std::max(im::GetItemRectMax().y - pos.y, 0.0f);
      table.measured = true;
      return table.height;
    }

    // Draws a built layout at the cursor, then leaves the cursor below it as one item of its height.
    void DrawLayout(DocLayout& layout, const Md::Document& doc, float width) noexcept
    {
      auto* const list = im::GetWindowDrawList();
      const im::ImVec2 origin = im::GetCursorScreenPos();
      const float body = layout.body;
      const float bandPad = kQuotePad * body;
      FaceSwitcher faces;
      float y = origin.y;
      float prevBottom = origin.y;
      bool prevQuoted = false;
      for (std::size_t i = 0; i < layout.blocks.size(); ++i) {
        auto& block = layout.blocks[i];
        y += block.gap;
        const float top = y;
        const float x = origin.x + block.indent;
        const float right = origin.x + width - (block.quoted ? bandPad : 0.0f);
        const bool nextQuoted = i + 1 < layout.blocks.size() && layout.blocks[i + 1].quoted;

        if (block.quoted) {
          // The shaded band, continuous across consecutive quoted blocks, rounded at its ends.
          const float bandTop = prevQuoted ? prevBottom : top - bandPad;
          const float bandBottom = top + block.height + bandPad;
          const im::ImVec2 bandMin{ origin.x, bandTop };
          const im::ImVec2 bandMax{ origin.x + width, bandBottom };
          if (im::IsRectVisible(bandMin, bandMax)) {
            im::ImDrawFlags corners = 0;
            if (!prevQuoted) {
              corners |= im::ImDrawFlags_RoundCornersTop;
            }
            if (!nextQuoted) {
              corners |= im::ImDrawFlags_RoundCornersBottom;
            }
            if (corners == 0) {
              corners = im::ImDrawFlags_RoundCornersNone;
            }
            im::ImDrawListManager::AddRectFilled(list, bandMin, bandMax, U32(Look::kPanel), kCodeRounding * body, corners);
          }
        }

        if (block.kind == Md::BlockKind::Table) {
          faces.Release(); // nothing pushed across BeginTable/EndTable
          block.height = DrawTable(layout, block, doc, im::ImVec2{ x, top }, std::max(right - x, 1.0f));
        } else if (block.height > 0.0f &&
                   im::IsRectVisible(im::ImVec2{ origin.x, top }, im::ImVec2{ origin.x + width, top + block.height })) {
          switch (block.kind) {
          case Md::BlockKind::Paragraph:
          case Md::BlockKind::Heading:
            DrawBox(list, block.text, im::ImVec2{ x, top }, body, faces);
            break;
          case Md::BlockKind::ListItem:
            DrawMarker(list, layout, block, im::ImVec2{ x, top }, faces);
            DrawBox(list, block.text, im::ImVec2{ x, top }, body, faces);
            break;
          case Md::BlockKind::CodeBlock:
            DrawCode(list, layout, block, im::ImVec2{ x, top }, im::ImVec2{ right, top + block.height }, faces);
            break;
          case Md::BlockKind::Rule: {
            const float mid = std::floor(top + block.height * 0.5f) + 0.5f;
            im::ImDrawListManager::AddLine(list, im::ImVec2{ x, mid }, im::ImVec2{ right, mid }, U32(Look::kBox), 1.0f);
            break;
          }
          case Md::BlockKind::Table:
            break;
          }
        }
        y = top + block.height;
        prevBottom = y;
        prevQuoted = block.quoted;
      }
      if (prevQuoted) {
        y += bandPad;
      }
      faces.Release();
      layout.height = y - origin.y;
      // One item for the whole reply, as tall as CachedHeight says, so an off-screen reply drawn
      // as a Dummy of that height takes the same room.
      im::SetCursorScreenPos(origin);
      im::Dummy(im::ImVec2{ width, layout.height });
    }
  }

  void MarkdownView::Draw(int replyId, const Md::Document& doc, std::string_view fallback, float width) noexcept
  {
    // Whole pixels, so a sub-pixel change in the pane's width does not rebuild.
    width = std::floor(width);
    const float fontSize = im::GetFontSize();
    const IdScope id{ replyId };
    std::shared_ptr<DocLayout> layout;
    try {
      const auto it = _cache.find(replyId);
      if (it != _cache.end() && it->second && it->second->width == width && it->second->fontSize == fontSize &&
          it->second->blockCount == doc.blocks.size()) {
        layout = it->second;
      } else {
        layout = Build(doc, width);
        layout->fontSize = fontSize;
        _cache[replyId] = layout;
      }
    } catch (...) {
      layout.reset();
      try {
        auto failed = std::make_shared<DocLayout>();
        failed->width = width;
        failed->fontSize = fontSize;
        failed->blockCount = doc.blocks.size();
        failed->failed = true;
        _cache[replyId] = std::move(failed);
      } catch (...) {}
    }
    if (!layout || layout->failed) {
      const auto length = static_cast<int>(std::min<std::size_t>(fallback.size(), 0x7fffffff));
      // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the precision bounds it
      im::TextWrapped("%.*s", length, fallback.data());
      return;
    }
    DrawLayout(*layout, doc, width);
  }

  float MarkdownView::CachedHeight(int replyId, float width) const noexcept
  {
    const auto it = _cache.find(replyId);
    if (it == _cache.end() || !it->second || it->second->failed || it->second->width != std::floor(width) ||
        it->second->fontSize != im::GetFontSize()) {
      return -1.0f;
    }
    return it->second->height;
  }

  float MarkdownView::EstimatedHeight(int replyId) const noexcept
  {
    const auto it = _cache.find(replyId);
    if (it == _cache.end() || !it->second || it->second->failed) {
      return -1.0f;
    }
    return it->second->height;
  }

  void MarkdownView::Forget(int replyId) noexcept
  {
    _cache.erase(replyId);
  }
}
