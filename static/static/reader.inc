<?php
/**
 * @file
 * The address rules and the link reader of a static copy.
 *
 * Pure functions with no Drush or Provision call in them, so the same file
 * is read by the fetch (static/fetch.inc) and by a test suite that runs it
 * against saved pages with no server, on every PHP the backend runs on. PHP
 * 5.6 floor: no ??, no type declarations, no arrow functions.
 *
 * The site being copied is not trusted: its pages, header lines, redirects
 * and database names are its own choice, and the task runs as the account's
 * system user. Nothing read here decides a file the task reads or writes, or
 * a host it asks: an address is kept only on the site's own name, a stored
 * name is proven before it is used (provision_static_name_safe()), and the
 * kind of a link is cut to a closed set of characters.
 *
 * $conf, passed to every rule, holds:
 *   host        the site's name, lower case
 *   scheme      http or https
 *   max_len     the longest address taken, path and query (1024)
 *   max_seg     the longest path segment taken (255)
 *   max_repeat  the count of one segment that refuses an address (3)
 */

/**
 * File extensions taken as files, not pages: a query on one is kept on the
 * request and dropped from the stored name.
 */
function provision_static_asset_pattern() {
  return '/\.(css|js|mjs|map|png|jpe?g|gif|webp|avif|svg|ico|bmp|tiff?|woff2?|ttf|otf|eot|mp4|webm|ogg|ogv|mp3|wav|m4a|pdf|zip|gz|txt|xml|json|csv|docx?|xlsx?|pptx?|odt|ods)$/iD';
}

/**
 * The paths never fetched, by rule name, each after an optional language
 * prefix: what a visitor without a login cannot use in a copy.
 */
function provision_static_never_rules() {
  return array(
    'login' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?user(?:/(?:login|register|password|logout|reset)(?:/|$)|/?$)#i',
    'admin' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?admin(?:/|$)#i',
    'form' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?(?:node/add(?:/|$)|(?:node|comment|taxonomy/term|user|media|block)/\d+/(?:edit|delete|revisions)(?:/|$)|comment/reply/)#i',
    'search' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?search(?:/|$)#i',
    'script' => '#\.(?:php[0-9]?|phtml|phar)(?:/|$)#i',
    'batch' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?(?:batch|system/ajax|views/ajax)(?:/|$)#i',
    'dotfile' => '#(?:^|/)\.(?!well-known(?:/|$))#',
  );
}

/**
 * Remove dot segments from a path (RFC 3986, section 5.2.4).
 */
function provision_static_remove_dots($path) {
  $out = array();
  $segs = explode('/', $path);
  $last = count($segs) - 1;
  foreach ($segs as $i => $s) {
    if ($s === '.') {
      if ($i == $last) {
        $out[] = '';
      }
      continue;
    }
    if ($s === '..') {
      if (count($out) > 1) {
        array_pop($out);
      }
      if ($i == $last) {
        $out[] = '';
      }
      continue;
    }
    $out[] = $s;
  }
  $r = implode('/', $out);
  if ($r === '' || $r[0] !== '/') {
    $r = '/' . $r;
  }
  return $r;
}

/**
 * Resolve $ref against the absolute address $base.
 *
 * @return string|false
 *   An absolute address, or FALSE for a scheme the fetch never takes
 *   (mailto:, javascript:, data:) and for a bare fragment.
 */
function provision_static_resolve($ref, $base) {
  $ref = trim(preg_replace('/[\t\n\r]/', '', (string) $ref));
  if ($ref === '') {
    return FALSE;
  }
  $frag = strpos($ref, '#');
  if ($frag !== FALSE) {
    $ref = substr($ref, 0, $frag);
    if ($ref === '') {
      return FALSE;
    }
  }
  if (preg_match('#^([a-z][a-z0-9+.-]*):#i', $ref, $m)) {
    $sch = strtolower($m[1]);
    if ($sch !== 'http' && $sch !== 'https') {
      return FALSE;
    }
    $p = @parse_url($ref);
    if (!$p || !isset($p['host'])) {
      return FALSE;
    }
    $path = isset($p['path']) ? $p['path'] : '/';
    return $sch . '://' . strtolower($p['host'])
      . (isset($p['port']) ? ':' . $p['port'] : '')
      . provision_static_remove_dots($path)
      . (isset($p['query']) ? '?' . $p['query'] : '');
  }
  $b = @parse_url($base);
  if (!$b || !isset($b['scheme']) || !isset($b['host'])) {
    return FALSE;
  }
  $bpath = isset($b['path']) ? $b['path'] : '/';
  $auth = $b['scheme'] . '://' . $b['host'] . (isset($b['port']) ? ':' . $b['port'] : '');
  if (substr($ref, 0, 2) === '//') {
    return provision_static_resolve($b['scheme'] . ':' . $ref, $base);
  }
  $q = '';
  $qp = strpos($ref, '?');
  if ($qp !== FALSE) {
    $q = substr($ref, $qp);
    $ref = substr($ref, 0, $qp);
  }
  if ($ref === '') {
    return $auth . $bpath . ($q !== '' ? $q : (isset($b['query']) ? '?' . $b['query'] : ''));
  }
  if ($ref[0] === '/') {
    return $auth . provision_static_remove_dots($ref) . $q;
  }
  $dir = substr($bpath, 0, strrpos($bpath, '/') + 1);
  return $auth . provision_static_remove_dots($dir . $ref) . $q;
}

/**
 * Whether a raw link is a host name typed without its scheme.
 *
 * Read as a relative path, such a link (www.example.org/page) is followed
 * into itself one round after another. A relative file name (page.html,
 * a.php) is no host: the first segment must start with www. or hold two
 * dots, or end in a common top-level domain and be followed by a path, and
 * its last label must not be a file extension.
 */
function provision_static_is_schemeless($raw) {
  if (preg_match('#^(?:[a-z][a-z0-9+.-]*:|/|\.|\?|\#)#i', $raw)) {
    return FALSE;
  }
  if (!preg_match('#^((?:www\.)?[a-z0-9-]+(?:\.[a-z0-9-]+)*\.([a-z]{2,24}))(?:[/?:]|$)#i', $raw, $hm)) {
    return FALSE;
  }
  if (preg_match('/^(?:html?|php\d?|aspx?|jsp|cgi|pl|shtml|xhtml|css|js|json|xml|txt|pdf|jpe?g|png|gif|svg|webp|avif|ico|zip|gz|mp[34]|webm|woff2?|ttf|csv|docx?|xlsx?)$/iD', $hm[2])) {
    return FALSE;
  }
  return stripos($hm[1], 'www.') === 0
    || substr_count($hm[1], '.') >= 2
    || (preg_match('/^(?:com|org|net|edu|gov|info|biz|io|eu|pl|de|uk|fr|nl|ru|us|ca|au)$/iD', $hm[2])
      && preg_match('#^[^/?]+[/?]#', $raw));
}

/**
 * Decide what to do with an absolute address found on a page.
 *
 * @param string $abs
 *   The address as provision_static_resolve() made it.
 * @param string $raw
 *   The link as written on the page.
 * @param array $conf
 *   The rules' settings (see the file's docblock).
 *
 * @return array
 *   array(key, request) to queue, where key is the address as stored (a
 *   query on a file dropped) and request the address asked for; or
 *   array(FALSE, rule) when refused.
 */
function provision_static_rule($abs, $raw, $conf) {
  if (provision_static_is_schemeless($raw)) {
    return array(FALSE, 'schemeless');
  }
  // A control character, raw or encoded, has no place in an address, and
  // would reach a run file or a stored name.
  if (preg_match('/[\x00-\x1F\x7F]/', $abs) || preg_match('/[\x00-\x1F\x7F]/', rawurldecode($abs))) {
    return array(FALSE, 'unparsable');
  }
  $p = @parse_url($abs);
  if (!$p || !isset($p['host']) || !isset($p['scheme'])) {
    return array(FALSE, 'unparsable');
  }
  $default_port = ($conf['scheme'] === 'https') ? 443 : 80;
  if (strtolower($p['host']) !== $conf['host'] || (isset($p['port']) && (int) $p['port'] !== $default_port)) {
    return array(FALSE, 'other-host');
  }
  if (strtolower($p['scheme']) !== $conf['scheme']) {
    return array(FALSE, 'other-scheme');
  }
  $path = isset($p['path']) ? $p['path'] : '/';
  $query = isset($p['query']) ? $p['query'] : '';
  if (strlen($path) + strlen($query) + 1 > $conf['max_len']) {
    return array(FALSE, 'too-long');
  }
  $seen = array();
  foreach (explode('/', trim($path, '/')) as $s) {
    if (strlen($s) > $conf['max_seg']) {
      return array(FALSE, 'segment-too-long');
    }
    if ($s === '') {
      continue;
    }
    $seen[$s] = isset($seen[$s]) ? $seen[$s] + 1 : 1;
    if ($seen[$s] >= $conf['max_repeat']) {
      return array(FALSE, 'segment-repeat');
    }
  }
  if (!preg_match('//u', rawurldecode($path . '?' . $query))) {
    return array(FALSE, 'not-utf8');
  }
  // A stored name must hold no byte a file system or an object store
  // refuses, and no folder step: nothing decoded may reach a name that way.
  $decoded = rawurldecode($path);
  if (strpos($decoded, "\0") !== FALSE || preg_match('#(?:^|/)\.\.?(?:/|$)#', $decoded)) {
    return array(FALSE, 'unparsable');
  }
  foreach (provision_static_never_rules() as $rule => $re) {
    if (preg_match($re, $path) || preg_match($re, $decoded)) {
      return array(FALSE, 'never-' . $rule);
    }
  }
  $isasset = preg_match(provision_static_asset_pattern(), $path);
  if ($query !== '') {
    if ($isasset) {
      return array($path, $path . '?' . $query);
    }
    if (preg_match('/^page=(\d{1,6})$/D', $query)) {
      return array($path . '?' . $query, $path . '?' . $query);
    }
    $names = array();
    foreach (explode('&', $query) as $pair) {
      $n = rawurldecode((string) strtok($pair, '='));
      $names[] = preg_replace('/\[.*$/', '[]', $n);
    }
    return array(FALSE, 'query:' . implode(',', array_unique($names)));
  }
  return array($path, $path);
}

/**
 * The stored name of an answer, relative to the copy's docroot.
 *
 * A page at /a/b is a/b/index.html, a pager page a/b/index.page-2.html, a
 * file whose address has an extension keeps its path, and an address with no
 * extension that is no page is stored as index.xml, index.json or index.txt
 * by its content type. FALSE for any other answer.
 */
function provision_static_store_name($key, $ctype) {
  $qp = strpos($key, '?');
  $path = $qp === FALSE ? $key : substr($key, 0, $qp);
  $query = $qp === FALSE ? '' : substr($key, $qp + 1);
  $rel = rawurldecode(ltrim($path, '/'));
  $ishtml = stripos($ctype, 'text/html') === 0;
  $last = basename('/' . $rel);
  $hasext = $rel !== '' && substr($rel, -1) !== '/' && preg_match('/\.[A-Za-z0-9]{1,5}$/D', $last);
  if ($hasext && (!$ishtml || preg_match(provision_static_asset_pattern(), $path) || preg_match('/\.html?$/iD', $last))) {
    return $rel;
  }
  $dir = rtrim($rel, '/');
  $dir = $dir === '' ? '' : $dir . '/';
  if ($ishtml) {
    if ($query !== '' && preg_match('/^page=(\d+)$/D', $query, $m)) {
      return $dir . 'index.page-' . $m[1] . '.html';
    }
    return $dir . 'index.html';
  }
  if (stripos($ctype, 'xml') !== FALSE) {
    return $dir . 'index.xml';
  }
  if (stripos($ctype, 'json') !== FALSE) {
    return $dir . 'index.json';
  }
  if (stripos($ctype, 'text/plain') === 0) {
    return $dir . 'index.txt';
  }
  return FALSE;
}

/**
 * Whether a stored name may be used under the staging folder: a relative
 * path with no empty, dot or dot-dot segment and no control character. The
 * store proves the folder's real path too, once it is made.
 */
function provision_static_name_safe($name) {
  $name = (string) $name;
  if ($name === '' || $name[0] === '/' || preg_match('/[\x00-\x1F\x7F]/', $name)) {
    return FALSE;
  }
  foreach (explode('/', $name) as $seg) {
    if ($seg === '' || $seg === '.' || $seg === '..') {
      return FALSE;
    }
  }
  return TRUE;
}

/**
 * A word of a link's kind from page text (a tag name, a rel value): lower
 * case, white space as one space, nothing but letters, digits, spaces and
 * hyphens, at most $max characters.
 */
function provision_static_kind_word($text, $max = 32) {
  $w = preg_replace('/\s+/', ' ', strtolower((string) $text));
  $w = trim(preg_replace('/[^a-z0-9 -]/', '', $w));
  return rtrim(substr($w, 0, $max));
}

/**
 * Whether a kind read back from a queue line is one the engine writes.
 */
function provision_static_kind_ok($kind) {
  return (bool) preg_match('/^[a-z0-9@: -]{1,64}$/D', (string) $kind);
}

/**
 * The names the copy's vhost tries for an address, in its own order: the
 * page file, the file itself, then the three stored kinds of a non-page.
 */
function provision_static_served_names($key) {
  $qp = strpos($key, '?');
  $path = $qp === FALSE ? $key : substr($key, 0, $qp);
  $query = $qp === FALSE ? '' : substr($key, $qp + 1);
  $rel = rtrim(rawurldecode(ltrim($path, '/')), '/');
  $dir = $rel === '' ? '' : $rel . '/';
  $page = 'index.html';
  if (preg_match('/^page=(\d{1,6})$/D', $query, $m)) {
    $page = 'index.page-' . $m[1] . '.html';
  }
  $names = array($dir . $page);
  if ($rel !== '') {
    $names[] = $rel;
  }
  foreach (array('index.xml', 'index.json', 'index.txt') as $kind) {
    $names[] = $dir . $kind;
  }
  return $names;
}

/**
 * The links of a style sheet: url() and @import.
 */
function provision_static_css_links($css) {
  $out = array();
  if (preg_match_all('/url\(\s*([\'"]?)([^\'")]+)\1\s*\)/i', $css, $m)) {
    foreach ($m[2] as $u) {
      if (strncasecmp($u, 'data:', 5) !== 0) {
        $out[] = array($u, 'css-url');
      }
    }
  }
  if (preg_match_all('/@import\s+([\'"])([^\'"]+)\1/i', $css, $m)) {
    foreach ($m[2] as $u) {
      $out[] = array($u, 'css-import');
    }
  }
  return $out;
}

/**
 * The addresses of a srcset value.
 */
function provision_static_srcset($v) {
  $out = array();
  foreach (preg_split('/,\s+/', trim((string) $v)) as $part) {
    $u = preg_split('/\s+/', trim($part));
    if ($u[0] !== '') {
      $out[] = $u[0];
    }
  }
  return $out;
}

/**
 * The addresses a sitemap, a sitemap index or a robots file names.
 */
function provision_static_sitemap_links($body, $ctype) {
  $out = array();
  if (stripos($ctype, 'xml') !== FALSE
    && (strpos($body, '<urlset') !== FALSE || strpos($body, '<sitemapindex') !== FALSE)
    && preg_match_all('#<loc>\s*([^<\s]+)\s*</loc>#i', $body, $m)) {
    foreach ($m[1] as $u) {
      $out[] = array(html_entity_decode($u, ENT_QUOTES, 'UTF-8'), 'sitemap');
    }
  }
  if (stripos($ctype, 'text/plain') === 0 && preg_match_all('/^\s*Sitemap:\s*(\S+)/mi', $body, $m)) {
    foreach ($m[1] as $u) {
      $out[] = array($u, 'sitemap');
    }
  }
  return $out;
}

/**
 * The links of a page, and what else the report counts on it.
 *
 * @return array
 *   'links': array of array(raw link, kind); 'base': the address relative
 *   links resolve against (a <base> element wins); 'forms': array of
 *   array(form id, action); 'title': the page's title; 'lang': its
 *   <html lang>; 'ajax': whether the page names the site's AJAX paths.
 */
function provision_static_html_links($html, $page) {
  $result = array('links' => array(), 'base' => $page, 'forms' => array(), 'title' => '', 'lang' => '', 'ajax' => FALSE);
  $doc = new DOMDocument();
  $prev = libxml_use_internal_errors(TRUE);
  $loaded = $doc->loadHTML('<?xml encoding="UTF-8">' . $html);
  libxml_clear_errors();
  libxml_use_internal_errors($prev);
  if (!$loaded) {
    return $result;
  }
  $xp = new DOMXPath($doc);
  foreach ($xp->query('//base[@href]') as $b) {
    $r = provision_static_resolve($b->getAttribute('href'), $page);
    if ($r) {
      $result['base'] = $r;
    }
    break;
  }
  foreach ($xp->query('//title') as $t) {
    $result['title'] = trim(preg_replace('/\s+/u', ' ', $t->textContent));
    break;
  }
  foreach ($xp->query('//html[@lang]') as $h) {
    $result['lang'] = trim($h->getAttribute('lang'));
    break;
  }
  $out = array();
  $attrs = array(
    'href' => '//a[@href]|//link[@href]|//area[@href]',
    'src' => '//*[@src]',
    'poster' => '//*[@poster]',
    'data' => '//object[@data]',
  );
  foreach ($attrs as $at => $q) {
    foreach ($xp->query($q) as $n) {
      $tag = provision_static_kind_word($n->nodeName, 16);
      $kind = $tag . '@' . $at;
      if ($tag === 'link') {
        $kind .= ':' . provision_static_kind_word($n->getAttribute('rel'));
      }
      $out[] = array($n->getAttribute($at), $kind);
    }
  }
  foreach ($xp->query('//*[@srcset]') as $n) {
    foreach (provision_static_srcset($n->getAttribute('srcset')) as $u) {
      $out[] = array($u, provision_static_kind_word($n->nodeName, 16) . '@srcset');
    }
  }
  // The usual lazy-loading attributes.
  $lazy = array('data-src', 'data-lazy-src', 'data-original', 'data-bg', 'data-background', 'data-background-image', 'data-full-src', 'data-hi-res-src');
  foreach ($lazy as $at) {
    foreach ($xp->query('//*[@' . $at . ']') as $n) {
      $v = trim($n->getAttribute($at));
      $v = preg_replace('/^url\(([\'"]?)(.*)\1\)$/D', '$2', $v);
      $out[] = array($v, 'lazy@' . $at);
    }
  }
  foreach (array('data-srcset', 'data-lazy-srcset') as $at) {
    foreach ($xp->query('//*[@' . $at . ']') as $n) {
      foreach (provision_static_srcset($n->getAttribute($at)) as $u) {
        $out[] = array($u, 'lazy@' . $at);
      }
    }
  }
  foreach ($xp->query('//*[@style]') as $n) {
    foreach (provision_static_css_links($n->getAttribute('style')) as $l) {
      $out[] = array($l[0], 'style-attr');
    }
  }
  foreach ($xp->query('//style') as $n) {
    foreach (provision_static_css_links($n->textContent) as $l) {
      $out[] = array($l[0], 'style-el');
    }
  }
  foreach ($xp->query('//form') as $f) {
    $fid = '';
    foreach ($xp->query('.//input[@name="form_id"]', $f) as $i) {
      $fid = $i->getAttribute('value');
    }
    if ($fid === '') {
      $fid = '#' . $f->getAttribute('id');
    }
    $result['forms'][] = array($fid, $f->getAttribute('action'));
  }
  $result['links'] = $out;
  $result['ajax'] = (strpos($html, '/views/ajax') !== FALSE || strpos($html, '/system/ajax') !== FALSE);
  return $result;
}
