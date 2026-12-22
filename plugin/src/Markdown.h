#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ClaudeChat::Md
{
  struct Span
  {
    std::string text;
    bool bold = false, italic = false, strike = false, code = false, link = false;
  };

  enum class BlockKind
  {
    Paragraph,
    Heading,
    CodeBlock,
    ListItem,
    Rule,
    Table
  };

  struct Cell
  {
    std::vector<Span> spans;
  };

  struct Block
  {
    BlockKind kind = BlockKind::Paragraph;
    int headingLevel = 0; // Heading: 1-6
    int listDepth = 0;    // 0 outside lists; 1 = top-level list. Set on ListItem and on later
                          // paragraphs/code inside the same item (indent, no bullet)
    bool ordered = false;
    int number = 0; // ListItem
    bool taskChecked = false;
    bool task = false;                   // ListItem from "- [ ]" / "- [x]"
    int quoteDepth = 0;                  // any block inside one or more ">"
    std::vector<Span> spans;             // Paragraph, Heading, ListItem
    std::string code;                    // CodeBlock: lines joined by '\n', no trailing newline
    std::vector<std::vector<Cell>> rows; // Table: rows[0] is the header row
  };

  struct Document
  {
    std::vector<Block> blocks;
  };

  // Parses with md4c (tables, strikethrough, task lists; raw HTML stays text). nullopt if md4c
  // fails. Never throws.
  std::optional<Document> Parse(std::string_view markdown);
}
