# 用 docs/GUIDE.md、docs/GUIDE.zh-CN.md 和 docs/RULES.md 生成随安装包附带的使用说明（一个网页，中英文都在里面，不依赖别的文件）
# 用法：python3 tools/make_manual.py 输出.html
import base64, html, os, re, sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VERSION = open(os.path.join(HERE, 'VERSION')).read().strip()

# 每种语言：(语言, 说明文件, 安装一节的标题, 数据表一节的标题, 依次收入哪些章节)
BOOKS = [
    ('en', 'docs/GUIDE.md', 'Install', 'All legs, bodies and weapons',
     ['Download', 'First start', 'Mouse', 'Keyboard shortcuts', 'Settings', 'Good to know', 'If something does not work',
      'What this version changes', 'How movement works', 'How damage works', 'PARTS', 'Licence', 'Disclaimer']),
    ('zh', 'docs/GUIDE.zh-CN.md', '安装', '全部腿部、机身和武器',
     ['下载', '第一次启动', '鼠标', '快捷键', '设置', '请留意', '遇到问题时', '本版改了什么', '移动系统', '伤害系统', 'PARTS', '许可', '免责声明']),
]

# 数据表的中文：表头和内容
WORDS = {
    'Legs': '腿部', 'Bodies': '机身', 'Weapons': '武器', 'Side': '阵营', 'Capacity': '承载', 'Power need': '耗能', 'Speed min–max': '速度（最小–最大）',
    'Armour': '装甲', 'Hit points': '生命', 'Price': '价格', 'Body': '机身', 'Weight': '重量', 'Power': '动力', 'Sight': '视距', 'Weapon': '武器',
    'Damage': '伤害', 'Piercing': '穿甲', 'Shells per volley': '每轮弹数', 'Range': '射程', 'Reload value': '装填值', 'Hits aircraft': '能打飞行机甲',
    'Used by': '使用方', 'Firehawks': '火鹰军团', 'Empire': '帝国卫队', 'Earth': '联邦部队', 'all': '全部', 'yes': '能', 'no': '不能',
    'tracks': '履带', 'wheels': '轮式', 'bike': '摩托', 'flies': '飞行',
}
NOTE_ZH = '腿部的承载不小于机身与武器的重量之和、机身的动力不小于腿部的耗能，这样的设计才允许生产。生命和装甲是腿部与机身相加。个别任务里出现的两栖气垫腿没有列出。'


def cell_zh(c):
    m = re.match(r'(.+?)(?:, (\w+))? \(([^()]*[\u4e00-\u9fff][^()]*)\)$', c)  # “Hard Rock, tracks (硬石)” → “硬石（履带）”
    if m:
        return m[3] + ('（%s）' % WORDS[m[2]] if m[2] else '')
    return '、'.join(WORDS.get(x, x) for x in c.split(', '))


def inline(t, lang):  # 行内格式：代码、粗体、链接
    keep = []

    def code(m):
        keep.append('<code>%s</code>' % html.escape(m[1]))
        return '\0%d\0' % (len(keep) - 1)

    t = html.escape(re.sub(r'`([^`]+)`', code, t), quote=False)
    t = re.sub(r'&lt;(https?://[^&]+)&gt;', r'<a href="\1">\1</a>', t)
    t = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', t)
    t = re.sub(r'(?<![\w*])\*([^*\s][^*]*?)\*(?![\w*])', r'<em>\1</em>', t)

    def link(m):
        to = m[2]
        if to.startswith('#'):
            return '<a href="#%s-%s">%s</a>' % (lang, to[1:], m[1])
        if to.endswith('RULES.md'):
            return '<a href="#%s-parts">%s</a>' % (lang, BOOKS[lang == 'zh'][3])
        return '<a href="%s">%s</a>' % (to, m[1]) if to.startswith('http') else m[1]

    t = re.sub(r'\[([^\]]+)\]\(([^)]+)\)', link, t)
    return re.sub('\0(\\d+)\0', lambda m: keep[int(m[1])], t)


def convert(text, lang):  # Markdown → HTML（只处理说明文件里用到的写法）
    out, lines, i = [], text.strip('\n').split('\n'), 0
    while i < len(lines):
        s = lines[i]
        if not s.strip():
            i += 1
        elif s.startswith('```'):
            j = i + 1
            while not lines[j].startswith('```'):
                j += 1
            out.append('<pre>%s</pre>' % html.escape('\n'.join(lines[i + 1:j])))
            i = j + 1
        elif s.startswith('#'):
            n = len(s) - len(s.lstrip('#'))
            out.append('<h%d>%s</h%d>' % (n, inline(s[n:].strip(), lang), n))
            i += 1
        elif s.startswith('|'):
            rows = []
            while i < len(lines) and lines[i].startswith('|'):
                rows.append([c.strip() for c in lines[i].strip().strip('|').split('|')])
                i += 1
            head, body = rows[0], rows[2:]
            row = lambda r, tag: '<tr>%s</tr>' % ''.join('<%s>%s</%s>' % (tag, inline(c, lang), tag) for c in r)
            top = '<thead>%s</thead>' % row(head, 'th') if any(head) else ''
            out.append('<div class="table"><table>%s<tbody>%s</tbody></table></div>' % (top, ''.join(row(r, 'td') for r in body)))
        elif re.match(r'(- |\d+\. )', s):
            tag, items = 'ul' if s[0] == '-' else 'ol', []
            while i < len(lines) and re.match(r'(- |\d+\. )', lines[i]):
                items.append('<li>%s</li>' % inline(re.sub(r'^(- |\d+\. )', '', lines[i]), lang))
                i += 1
            out.append('<%s>%s</%s>' % (tag, ''.join(items), tag))
        elif s.startswith('>'):
            out.append('<blockquote><p>%s</p></blockquote>' % inline(s.lstrip('> '), lang))
            i += 1
        else:
            out.append('<p>%s</p>' % inline(s, lang))
            i += 1
    return '\n'.join(out)


def sections(text):  # 按二级标题切开
    parts = re.split(r'^## (.+)$', text, flags=re.M)
    return parts[0], dict(zip(parts[1::2], parts[2::2]))


rules = open(os.path.join(HERE, 'docs/RULES.md'), encoding='utf-8').read()
parts = sections(rules)[1]['Parts']
picture = base64.b64encode(open(os.path.join(HERE, 'docs/machines.png'), 'rb').read()).decode()
mains = []
for lang, name, install, table, order in BOOKS:
    intro, sec = sections(open(os.path.join(HERE, name), encoding='utf-8').read())
    first = [x for x in intro.split('\n') if x and not re.match(r'[#\[!>]', x)][0]
    note = [x for x in intro.split('\n') if x.startswith('>')][0]
    body, toc = [], []
    for title in order:
        slug = re.sub(r'[^\w -]', '', title.lower()).replace(' ', '-')
        if title == 'PARTS':
            title, slug, text = table, 'parts', parts
            if lang == 'zh':
                rows = [[cell_zh(c.strip()) for c in l.strip().strip('|').split('|')] if l.startswith('|') and '---' not in l else l
                        for l in text.strip().split('\n')]
                text = '\n'.join('| %s |' % ' | '.join(r) if isinstance(r, list) else '### ' + WORDS[r[4:]] if r.startswith('### ') else r for r in rows)
                text = text[:text.rindex('\n\n')] + '\n\n' + NOTE_ZH
        else:
            text = sec[title]
        if title in ('Download', '下载'):  # 手册里只要显卡要求和两种系统的安装步骤
            need = [x for x in text.split('\n') if 'OpenGL 3.3' in x][0]
            title, text = install, need + '\n\n' + text[text.index('### Mac'):]
        text = text.replace('(RULES.md)（英文）', '(RULES.md)')  # 手册里的数据表已经是中文
        toc.append('<a href="#%s-%s">%s</a>' % (lang, slug, title))
        body.append('<section id="%s-%s">\n<h2>%s</h2>\n%s\n</section>' % (lang, slug, title, convert(text, lang)))
    mains.append('<main id="%s" lang="%s">\n<p class="lead">%s</p>\n<img src="data:image/png;base64,%s" alt="">\n%s\n<nav>%s</nav>\n%s\n</main>' % (
        lang, {'en': 'en', 'zh': 'zh-CN'}[lang], inline(first, lang), picture if lang == 'en' else '', convert(note, lang), ''.join(toc), '\n'.join(body)))

page = '''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>DarkFront HD %(v)s – Manual · 使用说明</title>
<style>
:root { --text: #1d2229; --soft: #56606d; --line: #d5dae1; --fill: #f3f5f8; --page: #fff; --link: #1f5fbf; color-scheme: light dark }
@media (prefers-color-scheme: dark) { :root { --text: #e4e8ee; --soft: #a3adba; --line: #3a424d; --fill: #232931; --page: #171b20; --link: #86b4f5 } }
* { box-sizing: border-box }
html { scroll-behavior: smooth }
body { margin: 0; background: var(--page); color: var(--text); font: 16px/1.6 -apple-system, "Segoe UI", "PingFang SC", "Microsoft YaHei", "Helvetica Neue", Arial, sans-serif }
header, main { max-width: 900px; margin: 0 auto; padding: 0 20px }
header { display: flex; flex-wrap: wrap; align-items: baseline; justify-content: space-between; gap: 8px 24px; padding-top: 32px }
h1 { font-size: 30px; line-height: 1.2; margin: 0 }
h1 small { font-size: 17px; font-weight: 400; color: var(--soft) }
h2 { font-size: 22px; margin: 44px 0 12px; padding-bottom: 6px; border-bottom: 1px solid var(--line) }
h3 { font-size: 17px; margin: 24px 0 8px }
.lead { font-size: 17px }
a { color: var(--link) }
.lang a, nav a { display: inline-block; text-decoration: none; border: 1px solid var(--line); border-radius: 6px; padding: 4px 11px }
.lang a { margin-left: 6px }
.lang a.on { background: var(--text); border-color: var(--text); color: var(--page) }
nav { display: flex; flex-wrap: wrap; gap: 8px; margin: 20px 0 }
img { display: block; width: 100%%; height: auto; border-radius: 8px; margin: 18px 0 }
blockquote { margin: 18px 0; padding: 4px 18px; background: var(--fill); border-radius: 8px }
.table { overflow-x: auto; margin: 10px 0 20px }
table { border-collapse: collapse; font-size: 15px }
th, td { border: 1px solid var(--line); padding: 6px 12px; text-align: left; vertical-align: top }
th { background: var(--fill) }
code, pre { font-family: ui-monospace, Menlo, Consolas, monospace; font-size: 14px; background: var(--fill); border-radius: 5px }
code { padding: 1px 4px; overflow-wrap: anywhere }
pre { padding: 12px 16px; overflow-x: auto }
main { padding-bottom: 60px; scroll-margin-top: 90px }
[hidden] { display: none }
@media print { .lang, nav { display: none } h2 { break-after: avoid } tr { break-inside: avoid } }
</style>
</head>
<body>
<header><h1>DarkFront HD <small>%(v)s</small></h1><div class="lang"><a href="#en">English</a><a href="#zh">简体中文</a></div></header>
%(main)s
<script>
// 只显示一种语言：先看地址里的 #，再看浏览器的语言；没有脚本时两种都显示
var pic = document.querySelector('#en img').src;
document.querySelector('#zh img').src = pic;
function show() {
  var h = location.hash.slice(1, 3), zh = h ? h === 'zh' : /^zh/i.test(navigator.language || '');
  document.getElementById('en').hidden = zh;
  document.getElementById('zh').hidden = !zh;
  document.documentElement.lang = zh ? 'zh-CN' : 'en';
  document.querySelectorAll('.lang a').forEach(function (a, i) { a.className = i === +zh ? 'on' : ''; });
  var t = location.hash.length > 3 && document.getElementById(decodeURIComponent(location.hash.slice(1)));
  if (t) t.scrollIntoView(); else if (h) scrollTo(0, 0);
}
addEventListener('hashchange', show);
show();
</script>
</body>
</html>
''' % {'v': VERSION, 'main': '\n'.join(mains)}
with open(sys.argv[1], 'w', encoding='utf-8', newline='\n') as f:
    f.write(page)
print(sys.argv[1], '%.0f KB' % (len(page.encode()) / 1000))
