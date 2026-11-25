#pragma once

#include <iosfwd>
#include <string>

namespace wb {

class Document;

/// Saves the document's geometry to a small, line-oriented text format:
/// polygons, loose edges, guide lines and text labels. Undo history is not
/// saved. Returns false and fills `error` when the stream cannot be written.
bool saveDocument(const Document& document, std::ostream& out, std::string* error = nullptr);

/// Replaces `document` with the contents of the stream. The file is parsed into
/// a temporary document first, so a malformed file leaves `document` untouched.
/// Returns false and fills `error` on bad input.
bool loadDocument(Document& document, std::istream& in, std::string* error = nullptr);

/// File-path convenience wrappers around the two functions above.
bool saveDocumentFile(const Document& document, const std::string& path,
                      std::string* error = nullptr);
bool loadDocumentFile(Document& document, const std::string& path,
                      std::string* error = nullptr);

}  // namespace wb
