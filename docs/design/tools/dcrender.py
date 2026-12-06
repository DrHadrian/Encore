"""Local preview of a .dc.html board (approximation of the Design canvas runtime, for checking layouts).

Runs each component's DCLogic script in node (renderVals with given props and optional state),
expands <sc-for>, <sc-if>, {{holes}} and <dc-import> recursively, writes a static HTML file.
Usage: python3 dcrender.py PROJECT_DIR Board.dc.html OUT.html [json-props] [json-state]
Blob urls (/_blob/<id>) are mapped to local files through BLOBMAP (json: {"/_blob/id": "/abs/path.png"}).
Check every mapping against the canvas asset itself (read_asset), not by its name: a wrong mapping makes the preview
lie (26 Nov: an asset named "knobsilver" was a black knob, so the preview showed silver and the canvas black).
"""
import json, os, re, subprocess, sys

PROJECT = sys.argv[1]
BLOBMAP = json.load(open(os.environ.get('BLOBMAP', '/home/claude/canvas/tools/blobmap.json')))


def run_vals(src, props, state):
    m = re.search(r'<script type="text/x-dc" data-dc-script[^>]*>(.*?)</script>', src, re.S)
    if not m:
        return {}
    js = ("class DCLogic{constructor(p){this.props=p||{};this.state={};}setState(o){this.state=Object.assign({},this.state,o)}forceUpdate(){}}\n"
          + m.group(1) +
          "\nvar c=new Component(%s);c.state=Object.assign(c.state||{},%s);var v=c.renderVals();"
          "console.log(JSON.stringify(v,function(k,x){return typeof x==='function'?'__fn__':x}));" % (json.dumps(props), json.dumps(state)))
    open('/tmp/_dc.js', 'w').write(js)
    r = subprocess.run(['node', '/tmp/_dc.js'], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stderr[:2000])
    return json.loads(r.stdout)


def lookup(path, scope):
    path = path.strip()
    if path in ('true', 'false'):
        return path == 'true'
    if re.fullmatch(r'-?[0-9.]+', path):
        return float(path)
    if path.startswith(("'", '"')):
        return path[1:-1]
    cur = scope
    for part in path.split('.'):
        if isinstance(cur, dict) and part in cur:
            cur = cur[part]
        else:
            return None
    return cur


def find_close(s, tag, start):
    """index of the matching </tag> for an opening tag that ends at `start`."""
    depth, i = 1, start
    pat = re.compile(r'<(/?)%s\b' % re.escape(tag))
    while True:
        m = pat.search(s, i)
        if not m:
            raise ValueError('unclosed ' + tag)
        depth += -1 if m.group(1) else 1
        if depth == 0:
            return m.start(), s.index('>', m.start()) + 1
        i = m.end()


def attrs(tagsrc):
    return dict(re.findall(r'([\w:-]+)="([^"]*)"', tagsrc))


def expand(s, scope, depth=0):
    out, i = [], 0
    pat = re.compile(r'<(sc-for|sc-if|dc-import)\b[^>]*>')
    while True:
        m = pat.search(s, i)
        if not m:
            out.append(subst(s[i:], scope)); break
        out.append(subst(s[i:m.start()], scope))
        tag = m.group(1); a = attrs(m.group(0))
        cs, ce = find_close(s, tag, m.end())
        inner = s[m.end():cs]
        if tag == 'sc-for':
            lst = lookup(re.sub(r'^\{\{|\}\}$', '', a['list']).strip(), scope) or []
            for idx, item in enumerate(lst):
                sc = dict(scope); sc[a.get('as', 'item')] = item; sc['$index'] = idx
                out.append(expand(inner, sc, depth))
        elif tag == 'sc-if':
            v = lookup(re.sub(r'^\{\{|\}\}$', '', a['value']).strip(), scope)
            if v:
                out.append(expand(inner, scope, depth))
        else:
            props = {}
            for k, v in a.items():
                if k in ('name', 'hint-size'):
                    continue
                key = re.sub(r'-(\w)', lambda mm: mm.group(1).upper(), k)
                hm = re.fullmatch(r'\{\{(.*)\}\}', v.strip())
                props[key] = lookup(hm.group(1), scope) if hm else subst(v, scope)
            out.append('<span data-import="%s" style="display:contents">%s</span>' % (a['name'], render_file(a['name'] + '.dc.html', props, {}, depth + 1)))
        i = ce
    return ''.join(out)


def subst(s, scope):
    def rep(m):
        v = lookup(m.group(1), scope)
        if v is None or v == '__fn__':
            return ''
        if isinstance(v, bool):
            return 'true' if v else 'false'
        if isinstance(v, float) and v.is_integer():
            return str(int(v))
        return str(v)
    s = re.sub(r'\{\{(.*?)\}\}', rep, s)
    for b, f in BLOBMAP.items():
        s = s.replace(b, 'file://' + f)
    return s


def render_file(name, props, state, depth=0):
    src = open(os.path.join(PROJECT, name)).read()
    vals = run_vals(src, props, state)
    body = re.search(r'<x-dc>(.*)</x-dc>', src, re.S).group(1)
    helmet = ''
    hm = re.search(r'<helmet>(.*?)</helmet>', body, re.S)
    if hm:
        helmet = hm.group(1); body = body.replace(hm.group(0), '')
    return helmet + expand(body, vals, depth)


if __name__ == '__main__':
    board, outp = sys.argv[2], sys.argv[3]
    props = json.loads(sys.argv[4]) if len(sys.argv) > 4 else {}
    state = json.loads(sys.argv[5]) if len(sys.argv) > 5 else {}
    html = render_file(board, props, state)
    open(outp, 'w').write('<!doctype html><html><head><meta charset="utf-8"></head><body style="margin:0;background:#1a1a1c">' + html + '</body></html>')
    print('wrote', outp)
