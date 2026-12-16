#pragma once
#include <memory>

// Only page geometry, cache and UI dependencies are simulated here.
namespace layout {
constexpr float bookmarkProgressEpsilon = 0.0001f;
struct Section {
  int currentPage = 0, pageCount = 3;
  bool partial = false;
  std::vector<uint32_t> offsets{0, 22, 38};
  bool isPartial() const { return partial; }
  bool isBuilding() const { return false; }
  int estimatedTotalPages() const { return pageCount; }
  std::optional<int> getPageForAnchor(int) const { return {}; }
  std::optional<uint32_t> getVisibleTextOffsetForPage(int page) const { return offsets.at(page); }
  std::optional<int> getPageForVisibleTextOffset(uint32_t offset) const {
    if (partial && offset > offsets.back()) return {};
    return int(std::upper_bound(offsets.begin(), offsets.end(), offset) - offsets.begin()) - 1;
  }
  std::string getTextFromSectionFile(int page) const { return "page " + std::to_string(page); }
};
struct Epub {
  float calculateProgress(int, float f) const { return f; }
  std::string getPath() const { return {}; }
};
struct BookmarkEntry {
  float percentage;
  std::string xpath, summary;
  int computedSpineIndex, computedChapterPageCount, computedChapterProgress;
  uint32_t visibleTextOffset;
  bool hasVisibleTextOffset = false;
};
struct SavedProgressPosition {
  float percentage;
  std::string xpath;
};
struct ProgressMapper {
  static SavedProgressPosition toSavedProgress(const std::shared_ptr<Epub>&, int page) { return {page * 0.5f, {}}; }
};
struct BookmarkFile {
  static bool save(std::string, const std::vector<BookmarkEntry>&) { return true; }
};
struct BookmarkUtil {
  static std::string sanitizeBookmarkSummary(std::string s) { return s; }
};
struct RenderLock {
  inline static bool held = false;
  RenderLock() {
    assert(!held);
    held = true;
  }
  ~RenderLock() { held = false; }
};
struct bleturner {
  static void acknowledgeLinkNote() {}
};
struct ReaderActivity {
  void onExit() { assert(!workerEntry); }
};
struct EpubReaderActivity : ReaderActivity {
  std::shared_ptr<Epub> epub = std::make_shared<Epub>();
  std::unique_ptr<Section> section = std::make_unique<Section>();
  OptionPopup readerDialog;
  std::unique_ptr<Narration> narration = std::make_unique<Narration>(readerDialog);
  int currentSpineIndex = 0, nextPageNumber = 0, narrationSpine = -1, narrationPage = -1;
  bool narrationManual = false, narrationNeedsNext = false, bookmarkRemoved = false, currentPageBookmarked = false;
  std::optional<uint32_t> pendingOffsetJump, currentPageVisibleOffset;
  std::optional<Narration::Word> pendingSpokenBookmark;
  std::vector<BookmarkEntry> cachedBookmarks;
  bool isAtEndOfBook() const { return currentSpineIndex >= 2; }
  void clearDeferredReposition() {}
  void requestUpdate() {}
  int getCurrentPosition(int page) const { return page; }
  void manualNarrationTurn();
  void syncNarrationPage();
  bool skipPages(int);
  void addBookmark();
  void updateBookmarkFlag();
  void onCovered();
  void onExit();
  bool covers(int, std::optional<uint32_t>);
  bool needsLayout();
};
#define LOG_DBG(...) ((void)0)
#include "word_layout.inc"
#undef LOG_DBG

inline void verify(const std::string& file, const std::string& cache) {
  EpubReaderActivity r;
  auto& n = *r.narration;
  assert(n.load(file, cache, 2));
  auto play = [&] {
    n.menu(0);
    r.readerDialog.choose(0);
    nowMs += 700;
    n.poll(0);
    Serial1.input = "SET MODE 1\r\n";
    n.poll(0);
    assert(n.active());
    r.syncNarrationPage();
  };
  n.jump(0, 0);
  r.syncNarrationPage();
  play();
  for (int i = 0; i < 700; ++i) {
    if (n.stream(0) == Narration::Step::Page) {
      ++r.section->currentPage;
      break;
    }
    delay(10);
  }
  assert(r.section->currentPage == 1);
  r.syncNarrationPage();
  r.addBookmark();
  assert(r.cachedBookmarks.size() == 1 && r.cachedBookmarks[0].visibleTextOffset == 14);
  assert(r.cachedBookmarks[0].summary == "page 0");
  r.onCovered();
  assert(!n.active() && !workerEntry);
  r.syncNarrationPage();
  assert(r.section->currentPage == 0);
  r.addBookmark();
  assert(r.cachedBookmarks.empty() && r.bookmarkRemoved);
  n.frame = n.words.start(1) + 500 * 16;
  r.addBookmark();
  assert(r.cachedBookmarks.empty() && r.pendingSpokenBookmark && r.pendingSpokenBookmark->spine == 1);
  const auto captured = r.pendingSpokenBookmark->offset;
  r.currentSpineIndex = 1;
  n.frame += 12000 * 16;
  r.addBookmark();
  assert(!r.pendingSpokenBookmark && r.cachedBookmarks.size() == 1 && r.cachedBookmarks[0].computedSpineIndex == 1);
  assert(r.cachedBookmarks[0].visibleTextOffset == captured);
  r.currentSpineIndex = 0;
  r.section->currentPage = 2;
  r.manualNarrationTurn();
  assert(n.spokenOffset(0) == 38);
  assert(r.skipPages(-1) && n.spokenOffset(0) == 0);
  r.section->currentPage = 2;
  r.manualNarrationTurn();
  play();
  assert(r.skipPages(-1) && n.spokenOffset(0) == 0);
  r.onCovered();
  auto& sec = *r.section;
  sec.partial = true;
  sec.pageCount = 20;
  sec.offsets.clear();
  for (int p = 0; p < 20; ++p) sec.offsets.push_back(p * 100);
  assert(r.covers(3, {}) && r.covers(3, 1700) && !r.covers(3, 2250));
  sec.currentPage = 19;
  assert(r.covers(3, 1900) && r.needsLayout());
  sec.currentPage = 18;
  assert(!r.needsLayout());
  n.jump(0, 2250);
  play();
  assert(!r.section && r.pendingOffsetJump && *r.pendingOffsetJump >= 2250);
  r.onExit();
  assert(!workerEntry && !r.narration);
  std::cout << "Reader integration passed for early bookmark toggles, chapter controls, partial layouts, suspension "
               "and exit.\n";
}
}  // namespace layout
