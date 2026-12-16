"""Compile the reader's actual page, bookmark and activity methods into the word test."""
import sys
from pathlib import Path

source = (Path(sys.argv[1])/'src/activities/reader/EpubReaderActivity.cpp').read_text('utf-8')


def method(name):
    start = source.index('EpubReaderActivity::'+name+'(')
    return source[source.rindex('\n', 0, start)+1:source.index('\n}', start)+2]


start = source.index('struct ProgressRange {')
end = source.index('\n}', source.index('bool bookmarkMatchesProgress('))+2
logic = [source[start:end]]
for name in ['manualNarrationTurn','syncNarrationPage','skipPages','addBookmark','updateBookmarkFlag','onCovered','onExit']:
    logic.append(method(name))
start = source.index('if (section->isPartial() &&\n', source.index('const bool anchorJump = !pendingAnchor.empty();'))
logic.append('bool EpubReaderActivity::covers(int target, std::optional<uint32_t> offsetJump) {'
             'bool anchorJump=false; int pendingAnchor=0; constexpr int PARTIAL_REBUILD_START_MARGIN=15;\n'+
             source[start:source.index(' {',start)]+' return true;\nreturn false;\n}')
start = source.index('int layoutTarget = section->currentPage;')
end = source.index('!makeRoomForChapterBuild()', start)
logic.append('bool EpubReaderActivity::needsLayout() {\n'+source[start:end]+'true) return true;\nreturn false;\n}')
Path('word_layout.inc').write_text('\n'.join(logic)+'\n',encoding='utf-8')
