#!/usr/bin/env python3
"""Make the Traditional Chinese translation from the Simplified one.

  python3 tools/i18n_zhhant.py work/zh-Hans.todo work/zh-Hant.todo

OpenCC's s2twp does the characters and most of the wording used in Taiwan (软件 -> 軟體, 视频 -> 影片,
网络 -> 網路). Two things it cannot do for us:

  * 文件 and 文档 swap meaning across the strait. In the Simplified text 文件 is a file and 文档 a document;
    in Taiwan those are 檔案 and 文件. They are set aside first so the swap doesn't eat itself.
  * a handful of words where Taiwan says something else again (品質, 存取, 捷徑, 系統匣…).

Anything that is not a Chinese character — {1}, \\n, ASCII, the leading "number|" — passes through untouched.
"""
import re
import sys

import opencc

HOLD = {'文件': '', '文档': ''}          # set aside before the conversion
PUT = {'': '檔案', '': '文件'}           # … and put back after it

AFTER = {                 # Taiwan says it differently; longest first
    '质量': '品質', '访问': '存取', '快捷方式': '捷徑', '回收站': '資源回收筒',
    '系统托盘': '系統匣', '托盘': '系統匣', '缩略图': '縮圖', '封面图': '縮圖',
    '分辨率': '解析度', '剪贴板': '剪貼簿', '默认': '預設', '鼠标': '滑鼠',
    '屏幕': '螢幕', '打印': '列印', '激活': '啟用', '卸载': '解除安裝',
    '内存': '記憶體', '硬盘': '硬碟', '网络': '網路', '信息': '資訊',
}

cc = opencc.OpenCC('s2twp')


def to_hant(s):
    for a, b in HOLD.items():
        s = s.replace(a, b)
    s = cc.convert(s)
    for a, b in PUT.items():
        s = s.replace(a, b)
    # by now the text is Traditional, so the keys have to be converted as well
    for a, b in sorted(AFTER.items(), key=lambda kv: -len(kv[0])):
        s = s.replace(cc.convert(a), b)
    return s


def main(src, dst):
    out, n = [], 0
    for line in open(src, encoding='utf-8').read().split('\n'):
        if not line.strip():
            continue
        m = re.match(r'^(\d+\|)(.*)$', line)
        if not m:
            out.append(line)
            continue
        hant = to_hant(m.group(2))
        for part in set(re.findall(r'\{\d\}', m.group(2))):   # the changing parts must survive
            assert part in hant, (part, line)
        assert hant.count('\\n') == m.group(2).count('\\n'), line
        out.append(m.group(1) + hant)
        n += 1
    open(dst, 'w', encoding='utf-8').write('\n'.join(out) + '\n')
    print('%d lines -> %s' % (n, dst))


if __name__ == '__main__':
    main(*sys.argv[1:])
