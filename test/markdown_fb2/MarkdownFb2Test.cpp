#include <Epub/BookMetadataCache.h>
#include <Fb2.h>
#include <Fb2Charset.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Markdown.h>
#include <Print.h>
#include <Txt.h>
#include <TxtToHtml.h>
#include <expat.h>
#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

#define EXPECT_TRUE(cond)                                                              \
  do {                                                                                 \
    if (!(cond)) {                                                                     \
      std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": expected " #cond "\n"; \
      gFailures++;                                                                     \
    }                                                                                  \
  } while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b)                                                                                   \
  do {                                                                                                    \
    const auto va = (a);                                                                                  \
    const auto vb = (b);                                                                                  \
    if (!(va == vb)) {                                                                                    \
      std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": expected " << va << " == " << vb << "\n"; \
      gFailures++;                                                                                        \
    }                                                                                                     \
  } while (0)

class StringPrint final : public Print {
 public:
  std::string str;
  size_t write(uint8_t b) override {
    str.push_back(static_cast<char>(b));
    return 1;
  }
  size_t write(const uint8_t* data, size_t size) override {
    str.append(reinterpret_cast<const char*>(data), size);
    return size;
  }
};

std::string readWholeFile(const std::string& sdPath) {
  const std::string hostPath = Storage.resolve(sdPath);
  std::ifstream in(hostPath, std::ios::binary);
  EXPECT_TRUE(in.is_open());
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void writeWholeFile(const std::string& sdPath, std::string_view data) {
  HalFile f;
  EXPECT_TRUE(Storage.openFileForWrite("TST", sdPath, f));
  EXPECT_EQ(f.write(data.data(), data.size()), data.size());
  EXPECT_TRUE(f.close());
}

void assertWellFormedXml(const std::string& xml, const std::string& label) {
  XML_Parser parser = XML_ParserCreate(nullptr);
  EXPECT_TRUE(parser != nullptr);
  const XML_Status st = XML_Parse(parser, xml.data(), static_cast<int>(xml.size()), XML_TRUE);
  if (st != XML_STATUS_OK) {
    std::cerr << "XML error in " << label << " line " << XML_GetCurrentLineNumber(parser) << ": "
              << XML_ErrorString(XML_GetErrorCode(parser)) << "\n";
    gFailures++;
  }
  XML_ParserFree(parser);
}

void appendU16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void appendU32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

void writeDeflatedZip(const std::string& sdPath, const std::string& entryName, const std::string& payload) {
  const uint32_t crc = static_cast<uint32_t>(
      crc32(0L, reinterpret_cast<const Bytef*>(payload.data()), static_cast<uInt>(payload.size())));
  std::vector<uint8_t> compressed(payload.size() + 64);
  z_stream zs{};
  EXPECT_EQ(deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY), Z_OK);
  zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(payload.data()));
  zs.avail_in = static_cast<uInt>(payload.size());
  zs.next_out = compressed.data();
  zs.avail_out = static_cast<uInt>(compressed.size());
  EXPECT_EQ(deflate(&zs, Z_FINISH), Z_STREAM_END);
  const uint32_t compSize = static_cast<uint32_t>(zs.total_out);
  deflateEnd(&zs);

  std::vector<uint8_t> zip;
  const uint32_t localOffset = 0;
  // Local file header
  appendU32(zip, 0x04034b50);
  appendU16(zip, 20);
  appendU16(zip, 0);
  appendU16(zip, 8);  // DEFLATE
  appendU16(zip, 0);
  appendU16(zip, 0);
  appendU32(zip, crc);
  appendU32(zip, compSize);
  appendU32(zip, static_cast<uint32_t>(payload.size()));
  appendU16(zip, static_cast<uint16_t>(entryName.size()));
  appendU16(zip, 0);
  zip.insert(zip.end(), entryName.begin(), entryName.end());
  zip.insert(zip.end(), compressed.begin(), compressed.begin() + compSize);

  const uint32_t cdOffset = static_cast<uint32_t>(zip.size());
  // Central directory header
  appendU32(zip, 0x02014b50);
  appendU16(zip, 20);
  appendU16(zip, 20);
  appendU16(zip, 0);
  appendU16(zip, 8);
  appendU16(zip, 0);
  appendU16(zip, 0);
  appendU32(zip, crc);
  appendU32(zip, compSize);
  appendU32(zip, static_cast<uint32_t>(payload.size()));
  appendU16(zip, static_cast<uint16_t>(entryName.size()));
  appendU16(zip, 0);
  appendU16(zip, 0);
  appendU16(zip, 0);
  appendU16(zip, 0);
  appendU32(zip, 0);
  appendU32(zip, localOffset);
  zip.insert(zip.end(), entryName.begin(), entryName.end());

  const uint32_t cdSize = static_cast<uint32_t>(zip.size()) - cdOffset;
  // End of central directory
  appendU32(zip, 0x06054b50);
  appendU16(zip, 0);
  appendU16(zip, 0);
  appendU16(zip, 1);
  appendU16(zip, 1);
  appendU32(zip, cdSize);
  appendU32(zip, cdOffset);
  appendU16(zip, 0);

  writeWholeFile(sdPath, std::string_view(reinterpret_cast<const char*>(zip.data()), zip.size()));
}

void testFsHelpersAndTxtRegression() {
  EXPECT_TRUE(FsHelpers::hasMarkdownExtension("doc.md"));
  EXPECT_TRUE(FsHelpers::hasMarkdownExtension("doc.MARKDOWN"));
  EXPECT_TRUE(FsHelpers::hasFb2Extension("book.fb2"));
  EXPECT_TRUE(FsHelpers::hasFb2Extension("book.FB2.ZIP"));
  EXPECT_TRUE(FsHelpers::hasFb2ZipExtension("book.fb2.zip"));
  EXPECT_FALSE(FsHelpers::hasFb2Extension("other.zip"));
  EXPECT_TRUE(FsHelpers::hasReflowableBookExtension("a.fb2.zip"));
  EXPECT_TRUE(FsHelpers::hasReflowableBookExtension("a.markdown"));
  EXPECT_EQ(FsHelpers::getFileNameWithoutExtension("/Books/story.fb2.zip"), std::string("story"));
  EXPECT_EQ(FsHelpers::getFileNameWithoutExtension("/Books/.fb2.zip"), std::string(".fb2.zip"));
  EXPECT_TRUE(Txt::isPlainTxt("notes.txt"));
  EXPECT_FALSE(Txt::isPlainTxt("notes.md"));

  StringPrint out;
  EXPECT_TRUE(TxtToHtml::stream("test.MD", "hello", out));
  EXPECT_TRUE(out.str.find("<!-- MD_CACHE_VERSION: 2 -->") != std::string::npos);
}

void testFb2CharsetTranscoder() {
  // 1. Windows-1251 fed in tiny 1-byte chunks with XML encoding rewrite.
  std::string win1251Xml = "<?xml version=\"1.0\" encoding=\"windows-1251\"?>\n<p>";
  // "Привет, мир! Ёжик" in Windows-1251:
  const unsigned char cp1251Text[] = {0xCF, 0xF0, 0xE8, 0xE2, 0xE5, 0xF2, ',',  ' ', 0xEC,
                                      0xE8, 0xF0, '!',  ' ',  0xA8, 0xE6, 0xE8, 0xEA};
  win1251Xml.append(reinterpret_cast<const char*>(cp1251Text), sizeof(cp1251Text));
  win1251Xml += "</p>";

  std::string out;
  auto sink = [](void* ctx, const char* utf8, size_t len) {
    static_cast<std::string*>(ctx)->append(utf8, len);
    return true;
  };
  Fb2CharsetTranscoder tc1(sink, &out);
  for (const char ch : win1251Xml) {
    const uint8_t b = static_cast<uint8_t>(ch);
    EXPECT_TRUE(tc1.feed(&b, 1));
  }
  EXPECT_TRUE(tc1.finish());
  EXPECT_TRUE(out.find("encoding=\"UTF-8\"") != std::string::npos);
  EXPECT_TRUE(out.find("Привет, мир! Ёжик") != std::string::npos);
  assertWellFormedXml(out, "win1251");

  // 2. UTF-16LE with BOM and multi-byte surrogate pair fed in 3-byte odd chunks.
  const std::u16string u16 = u"<?xml version=\"1.0\" encoding=\"utf-16le\"?><p>Hi 😀</p>";
  std::vector<uint8_t> u16Bytes = {0xFF, 0xFE};
  for (char16_t ch : u16) {
    appendU16(u16Bytes, static_cast<uint16_t>(ch));
  }
  out.clear();
  Fb2CharsetTranscoder tc2(sink, &out);
  for (size_t i = 0; i < u16Bytes.size(); i += 3) {
    const size_t n = std::min<size_t>(3, u16Bytes.size() - i);
    EXPECT_TRUE(tc2.feed(u16Bytes.data() + i, n));
  }
  EXPECT_TRUE(tc2.finish());
  EXPECT_TRUE(out.find("<p>Hi 😀</p>") != std::string::npos);
  assertWellFormedXml(out, "utf16le");

  // 3. UTF-8 multi-byte Cyrillic/Euro split across 1-byte reads (never corrupted).
  const std::string utf8In = "<?xml version=\"1.0\"?><p>Текст €</p>";
  out.clear();
  Fb2CharsetTranscoder tc3(sink, &out);
  for (const char ch : utf8In) {
    const uint8_t b = static_cast<uint8_t>(ch);
    EXPECT_TRUE(tc3.feed(&b, 1));
  }
  EXPECT_TRUE(tc3.finish());
  EXPECT_EQ(out, utf8In);
}

void testMarkdownReader() {
  // Fake cover PNG (1x1 minimal valid header) + local diagram
  const unsigned char pngStub[] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 0};
  writeWholeFile("/books/md/cover.png", std::string_view(reinterpret_cast<const char*>(pngStub), sizeof(pngStub)));
  writeWholeFile("/books/md/img/diagram.png",
                 std::string_view(reinterpret_cast<const char*>(pngStub), sizeof(pngStub)));

  const std::string mdPath = "/books/md/guide.markdown";
  const std::string mdCache = "/.crosspoint/md_test";
  std::string filler(320, 'x');

  const std::string mdContent =
      "---\n"
      "title: \"Inkade Test Guide\"\n"
      "author: [Alice, Bob]\n"
      "cover: cover.png\n"
      "---\n"
      "# Introduction\n\n"
      "Here is **bold**, *italic*, ~~strike~~, `inline & code`, and [jump](#details).\n\n"
      "> Quoted wisdom & insight.\n\n"
      "```cpp\n"
      "# Not A Chapter Heading\n"
      "if (a < b && c > d) { return 0; }\n"
      "```\n\n" +
      filler +
      "\n\n"
      "- [x] Done task\n"
      "- [ ] Pending task\n\n"
      "| Feature | Status | Score |\n"
      "|:--------|:------:|------:|\n"
      "| Markdown | Ready | 100 |\n\n"
      "![Architecture Diagram](img/diagram.png)\n\n"
      "## Details\n\n"
      "Section details with external [link](https://example.com) and safe raw <br> break.\n\n"
      "# Second Chapter\n\n"
      "Content in chapter two & invalid \x01 control.\n";

  writeWholeFile(mdPath, mdContent);

  std::string title, author;
  EXPECT_TRUE(Markdown::loadMetadata(mdPath, title, author));
  EXPECT_EQ(title, std::string("Inkade Test Guide"));
  EXPECT_EQ(author, std::string("Alice, Bob"));
  EXPECT_EQ(Markdown::findCoverImage(mdPath), std::string("/books/md/cover.png"));

  auto bmc = std::make_unique<BookMetadataCache>(mdCache);
  EXPECT_TRUE(Markdown::buildCache(mdPath, mdCache, bmc));
  EXPECT_EQ(bmc->coreMetadata.title, std::string("Inkade Test Guide"));
  EXPECT_EQ(bmc->coreMetadata.author, std::string("Alice, Bob"));
  EXPECT_EQ(bmc->coreMetadata.coverItemHref, std::string("/books/md/cover.png"));
  EXPECT_EQ(bmc->getSpineCount(), 2);
  EXPECT_EQ(bmc->getTocCount(), 3);
  EXPECT_EQ(bmc->getTocEntry(0).title, std::string("Introduction"));
  EXPECT_EQ(bmc->getTocEntry(1).title, std::string("Details"));
  EXPECT_EQ(bmc->getTocEntry(2).title, std::string("Second Chapter"));
  EXPECT_EQ(bmc->getTocEntry(2).spineIndex, 1);

  const std::string html0 = readWholeFile(mdCache + "/html/0.html");
  const std::string html1 = readWholeFile(mdCache + "/html/1.html");
  assertWellFormedXml(html0, "md/0.html");
  assertWellFormedXml(html1, "md/1.html");

  EXPECT_TRUE(html0.find("INKADE_MD_CACHE_VERSION: 3") != std::string::npos);
  EXPECT_TRUE(html0.find("<pre ") != std::string::npos);
  EXPECT_TRUE(html0.find("if (a &lt; b &amp;&amp; c &gt; d)") != std::string::npos);
  EXPECT_TRUE(html0.find("<ul style=\"list-style-type:none\">") != std::string::npos);
  EXPECT_TRUE(html0.find("<strong>[x]</strong> Done task") != std::string::npos);
  EXPECT_TRUE(html0.find("<strong>[&#160;]</strong> Pending task") != std::string::npos);
  EXPECT_TRUE(html0.find("<table border=\"1\">") != std::string::npos);
  EXPECT_TRUE(html0.find("style=\"text-align:right\"") != std::string::npos);
  EXPECT_TRUE(html0.find("<img src=\"__md_sd__/books/md/img/diagram.png\"") != std::string::npos);
  EXPECT_TRUE(html0.find("<a href=\"#details\">jump</a>") != std::string::npos);
  EXPECT_TRUE(html0.find("https://example.com") == std::string::npos);

  // Verify local image streaming via __md_sd__ prefix + path traversal guard.
  StringPrint imgStream;
  EXPECT_TRUE(Markdown::readItemToStream(mdPath, mdCache, "__md_sd__/books/md/img/diagram.png", imgStream));
  EXPECT_EQ(imgStream.str.size(), sizeof(pngStub));
  EXPECT_FALSE(Markdown::readItemToStream(mdPath, mdCache, "__md_sd__/.crosspoint/secret", imgStream));

  // Cache validation + auto-invalidation on file growth.
  EXPECT_TRUE(Markdown::validateCache(mdPath, mdCache));
  writeWholeFile(mdPath, mdContent + "\nExtra line");
  EXPECT_FALSE(Markdown::validateCache(mdPath, mdCache));

  // Verify H1 title fallback skips `# ` inside fenced code block.
  const std::string mdNoFm = "/books/md/nofm.md";
  writeWholeFile(mdNoFm, "```sh\n# shell comment\n```\n\n# Real Heading\n\nBody.\n");
  EXPECT_TRUE(Markdown::loadMetadata(mdNoFm, title, author));
  EXPECT_EQ(title, std::string("Real Heading"));
}

void testFb2AndFb2ZipReader() {
  // Base64 of 8-byte PNG header + payload: 89 50 4E 47 0D 0A 1A 0A 00 00 00 0D
  const std::string pngB64 = "iVBORw0KGgoAAAAN";

  const std::string fb2XmlUtf8 =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      "<FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\" xmlns:l=\"http://www.w3.org/1999/xlink\">\n"
      " <description>\n"
      "  <title-info>\n"
      "   <author><first-name>Ivan</first-name><last-name>Petrov</last-name></author>\n"
      "   <book-title>Звёздный Путь</book-title>\n"
      "   <annotation><p>Short intro note.</p></annotation>\n"
      "   <coverpage><image l:href=\"#cover_id\"/></coverpage>\n"
      "   <lang>ru</lang>\n"
      "   <sequence name=\"Cosmos\" number=\"2\"/>\n"
      "  </title-info>\n"
      " </description>\n"
      " <body>\n"
      "  <section>\n"
      "   <title><p>Глава 1</p></title>\n"
      "   <epigraph><p>To the stars</p><text-author>Author</text-author></epigraph>\n"
      "   <p>Main text with footnote<a l:href=\"#fn1\" type=\"note\">[1]</a> and untyped<a "
      "l:href=\"#fn2\">[2]</a>.</p>\n"
      "   <poem><stanza><v>Line one</v><v>Line two</v></stanza></poem>\n"
      "   <table><tr><th>Col</th><td>Val</td></tr></table>\n"
      "   <image l:href=\"#inline_id\" alt=\"Figure 1\"/>\n"
      "  </section>\n"
      "  <section id=\"untitled_sec\">\n"
      "   <p>Paragraph without section title.</p>\n"
      "  </section>\n"
      " </body>\n"
      " <body name=\"notes\">\n"
      "  <section id=\"fn1\"><title><p>1</p></title><p>First footnote explanation.</p></section>\n"
      "  <section id=\"fn2\"><title><p>2</p></title><p>Second footnote explanation.</p></section>\n"
      " </body>\n"
      " <binary id=\"cover_id\" content-type=\"application/octet-stream\">" +
      pngB64 +
      "</binary>\n"
      " <binary id=\"inline_id\" content-type=\"image/png\">" +
      pngB64 +
      "</binary>\n"
      "</FictionBook>\n";

  // 1. Test real DEFLATED .fb2.zip archive.
  const std::string fb2ZipPath = "/books/fb2/cosmos.fb2.zip";
  const std::string fb2ZipCache = "/.crosspoint/fb2_zip_test";
  writeDeflatedZip(fb2ZipPath, "cosmos.fb2", fb2XmlUtf8);

  std::string title, author;
  EXPECT_TRUE(Fb2::loadMetadata(fb2ZipPath, title, author));
  EXPECT_EQ(title, std::string("Звёздный Путь"));
  EXPECT_EQ(author, std::string("Ivan Petrov"));

  std::string series;
  std::optional<float> seriesIdx;
  EXPECT_TRUE(Fb2::loadSyncMetadata(fb2ZipPath, series, seriesIdx));
  EXPECT_EQ(series, std::string("Cosmos"));
  EXPECT_TRUE(seriesIdx.has_value());
  EXPECT_EQ(*seriesIdx, 2.0f);

  const std::string thumbPath = fb2ZipCache + "/thumb_200.bmp";
  EXPECT_TRUE(Fb2::generateThumbBmpFromSource(fb2ZipPath, fb2ZipCache, thumbPath, 200));
  EXPECT_TRUE(Storage.exists(thumbPath.c_str()));

  auto bmc = std::make_unique<BookMetadataCache>(fb2ZipCache);
  EXPECT_TRUE(Fb2::buildCache(fb2ZipPath, fb2ZipCache, bmc));
  EXPECT_EQ(bmc->coreMetadata.title, std::string("Звёздный Путь"));
  EXPECT_EQ(bmc->coreMetadata.author, std::string("Ivan Petrov"));
  EXPECT_EQ(bmc->coreMetadata.language, std::string("ru"));
  EXPECT_EQ(bmc->coreMetadata.coverItemHref, std::string("images/bin_0.png"));
  // Spine 0: annotation, Spine 1: Глава 1, Spine 2: untitled_sec, Spine 3: notes.html
  EXPECT_EQ(bmc->getSpineCount(), 4);
  EXPECT_EQ(bmc->getSpineEntry(3).href, std::string("notes.html"));

  for (int i = 0; i < bmc->getSpineCount(); i++) {
    assertWellFormedXml(readWholeFile(fb2ZipCache + "/html/" + std::to_string(i) + ".html"),
                        "fb2_zip/" + std::to_string(i) + ".html");
  }

  const std::string ch1 = readWholeFile(fb2ZipCache + "/html/1.html");
  EXPECT_TRUE(ch1.find("href=\"notes.html#fn1\"") != std::string::npos);
  EXPECT_TRUE(ch1.find("href=\"notes.html#fn2\"") != std::string::npos);
  EXPECT_TRUE(ch1.find("<img src=\"images/bin_1.png\"") != std::string::npos);
  EXPECT_TRUE(ch1.find("<br/>Line two") != std::string::npos);

  const std::string untitled = readWholeFile(fb2ZipCache + "/html/2.html");
  EXPECT_TRUE(untitled.find("<p id=\"untitled_sec\">") != std::string::npos);

  // Verify resolving both direct images/... and virtual notes.html through Fb2::readItemToStream.
  StringPrint noteStream;
  EXPECT_TRUE(Fb2::readItemToStream(fb2ZipPath, fb2ZipCache, "notes.html", noteStream));
  EXPECT_TRUE(noteStream.str.find("First footnote explanation.") != std::string::npos);

  size_t imgSize = 0;
  EXPECT_TRUE(Fb2::getItemSize(fb2ZipPath, fb2ZipCache, "images/bin_0.png", &imgSize));
  EXPECT_EQ(imgSize, 12u);

  // 2. Test raw Windows-1251 .fb2 file.
  const std::string winFb2Path = "/books/fb2/story_cp1251.fb2";
  const std::string winFb2Cache = "/.crosspoint/fb2_win1251_test";
  std::string cp1251Payload =
      "<?xml version=\"1.0\" encoding=\"windows-1251\"?>\n"
      "<FictionBook><description><title-info>"
      "<author><first-name>\xC0\xED\xED\xE0</first-name><last-name>\xCA\xE0\xF0\xE5\xED\xE8\xED\xE0</last-name></"
      "author>"
      "<book-title>\xD0\xEE\xEC\xE0\xED</book-title>"
      "</title-info></description>"
      "<body><section><title><p>\xD7\xE0\xF1\xF2\xFC 1</p></title>"
      "<p>\xCF\xF0\xE8\xE2\xE5\xF2 \xEC\xE8\xF0!</p></section></body></FictionBook>";
  writeWholeFile(winFb2Path, cp1251Payload);

  EXPECT_TRUE(Fb2::loadMetadata(winFb2Path, title, author));
  EXPECT_EQ(title, std::string("Роман"));
  EXPECT_EQ(author, std::string("Анна Каренина"));

  auto bmc2 = std::make_unique<BookMetadataCache>(winFb2Cache);
  EXPECT_TRUE(Fb2::buildCache(winFb2Path, winFb2Cache, bmc2));
  const std::string winHtml = readWholeFile(winFb2Cache + "/html/0.html");
  assertWellFormedXml(winHtml, "fb2_win1251/0.html");
  EXPECT_TRUE(winHtml.find("Привет мир!") != std::string::npos);
  EXPECT_TRUE(Fb2::validateCache(winFb2Path, winFb2Cache));
}

}  // namespace

int main() {
  const auto tempRoot = std::filesystem::temp_directory_path() / "inkade_m1_unit_test";
  std::error_code ec;
  std::filesystem::remove_all(tempRoot, ec);
  Storage.setRoot(tempRoot.string());

  testFsHelpersAndTxtRegression();
  testFb2CharsetTranscoder();
  testMarkdownReader();
  testFb2AndFb2ZipReader();

  std::filesystem::remove_all(tempRoot, ec);

  if (gFailures == 0) {
    std::cout << "ALL M1 HOST TESTS PASSED\n";
    return 0;
  }
  std::cerr << gFailures << " TEST FAILURE(S)\n";
  return 1;
}
