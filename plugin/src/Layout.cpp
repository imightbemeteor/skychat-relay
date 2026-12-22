#include "Layout.h"

#include <utility>

namespace ClaudeChat
{
  namespace
  {
    struct Piece
    {
      std::size_t span;
      std::string_view text;
      float width;
    };

    struct Wrapper
    {
      const std::vector<Md::Span>& spans;
      float width;
      const SpanMeasure& measure;

      std::vector<Line> lines;
      Line cur;
      float curX = 0.0f;
      std::vector<Piece> pending; // spaces waiting to see whether the next word fits
      float pendingW = 0.0f;
      bool softStart = false; // at the start of a line made by a soft break

      float Measure(std::size_t span, std::string_view text) const
      {
        const float w = measure(spans[span], text);
        return w > 0.0f ? w : 0.0f;
      }

      void Append(std::size_t span, std::string_view text, float w)
      {
        if (!cur.runs.empty() && cur.runs.back().span == span) {
          cur.runs.back().text.append(text);
        } else {
          cur.runs.push_back(Run{ span, std::string(text), 0.0f, 0.0f });
        }
        curX += w;
      }

      void EndLine()
      {
        // Re-measure merged runs so widths are over the whole run text, then make x contiguous.
        float x = 0.0f;
        for (auto& r : cur.runs) {
          r.x = x;
          r.width = Measure(r.span, r.text);
          x += r.width;
        }
        if (!cur.runs.empty()) {
          lines.push_back(std::move(cur));
        }
        cur = Line{};
        curX = 0.0f;
      }

      void SoftBreak()
      {
        EndLine();
        softStart = true;
      }

      void HardBreak()
      {
        pending.clear();
        pendingW = 0.0f;
        if (cur.runs.empty()) {
          lines.push_back(Line{});
        } else {
          EndLine();
        }
        softStart = false;
      }

      void Space(std::size_t span, std::string_view text)
      {
        if (softStart && cur.runs.empty() && pending.empty()) {
          return;
        }
        const float w = Measure(span, text);
        pending.push_back(Piece{ span, text, w });
        pendingW += w;
      }

      void FlushPending()
      {
        for (const auto& p : pending) {
          Append(p.span, p.text, p.width);
        }
        pending.clear();
        pendingW = 0.0f;
      }

      static std::size_t CharLen(std::string_view s)
      {
        const auto c = static_cast<unsigned char>(s[0]);
        std::size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (n > s.size()) {
          n = s.size();
        }
        // Never split before a stray continuation byte inside the claimed length.
        for (std::size_t i = 1; i < n; ++i) {
          if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            return i;
          }
        }
        return n;
      }

      void BreakWord(const std::vector<Piece>& word)
      {
        for (const auto& p : word) {
          std::string_view rest = p.text;
          while (!rest.empty()) {
            const auto n = CharLen(rest);
            const auto ch = rest.substr(0, n);
            const float w = Measure(p.span, ch);
            if (!cur.runs.empty() && curX + w > width) {
              SoftBreak();
            }
            Append(p.span, ch, w);
            rest.remove_prefix(n);
          }
        }
      }

      void Word(const std::vector<Piece>& word)
      {
        if (word.empty()) {
          return;
        }
        float ww = 0.0f;
        for (const auto& p : word) {
          ww += p.width;
        }
        if (cur.runs.empty() || curX + pendingW + ww <= width) {
          FlushPending();
        } else {
          pending.clear();
          pendingW = 0.0f;
          SoftBreak();
        }
        softStart = false;
        if (curX + ww <= width) {
          for (const auto& p : word) {
            Append(p.span, p.text, p.width);
          }
        } else if (!cur.runs.empty() && !word.empty()) {
          // Too wide even for an empty line only when we are mid-line (spaces flushed);
          // start fresh, then break by character.
          SoftBreak();
          softStart = false;
          BreakWord(word);
        } else {
          BreakWord(word);
        }
      }

      void Run_()
      {
        std::vector<Piece> word;
        for (std::size_t si = 0; si < spans.size(); ++si) {
          const std::string_view text = spans[si].text;
          std::size_t i = 0;
          while (i < text.size()) {
            const char c = text[i];
            if (c == ' ' || c == '\n' || c == '\r') {
              std::size_t j = i;
              while (j < text.size() && text[j] == c) {
                ++j;
              }
              Word(word);
              word.clear();
              if (c == ' ') {
                Space(si, text.substr(i, j - i));
              } else if (c == '\n') {
                for (std::size_t k = i; k < j; ++k) {
                  HardBreak();
                }
              }
              i = j;
            } else {
              std::size_t j = i;
              while (j < text.size() && text[j] != ' ' && text[j] != '\n' && text[j] != '\r') {
                ++j;
              }
              const auto piece = text.substr(i, j - i);
              word.push_back(Piece{ si, piece, Measure(si, piece) });
              i = j;
            }
          }
        }
        Word(word);
        pending.clear();
        EndLine();
      }
    };
  }

  std::vector<Line> WrapSpans(const std::vector<Md::Span>& spans, float width, const SpanMeasure& measure)
  {
    Wrapper w{ spans, width, measure, {}, {}, 0.0f, {}, 0.0f, false };
    w.Run_();
    return std::move(w.lines);
  }
}
