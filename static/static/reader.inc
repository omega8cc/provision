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
 *   user_list   TRUE when the site keeps everything below /user for listed
 *               addresses: those pages are left out then (absent: FALSE)
 */

/**
 * The fixed limits of the reader, the same on every host, each named in the
 * report when a run reaches it:
 *   - no link is read from a page or style sheet larger than
 *     PROVISION_STATIC_PAGE_MAX (the file is stored);
 *   - at most PROVISION_STATIC_LINKS_MAX links are taken from one page or
 *     style sheet, at most as many forms counted on one page and as many
 *     candidates read from one srcset list;
 *   - a sitemap or robots file is read up to PROVISION_STATIC_SITEMAP_MAX
 *     bytes and PROVISION_STATIC_SITEMAP_LINKS addresses, the sitemap
 *     protocol's own limits;
 *   - an address of more than PROVISION_STATIC_MAX_DEPTH path segments, as
 *     stored, is refused (too-deep): each segment is a folder of the copy;
 *   - no link is read from a page with an element of more than
 *     PROVISION_STATIC_ATTRS_MAX attributes (the file is stored): the HTML
 *     parser checks each attribute against the ones before it, a time that
 *     grows with the square of their number.
 */
define('PROVISION_STATIC_PAGE_MAX', 8388608);
define('PROVISION_STATIC_LINKS_MAX', 20000);
define('PROVISION_STATIC_SITEMAP_MAX', 52428800);
define('PROVISION_STATIC_SITEMAP_LINKS', 50000);
define('PROVISION_STATIC_MAX_DEPTH', 40);
define('PROVISION_STATIC_ATTRS_MAX', 1000);

/**
 * The options a page is parsed with: libxml's HTML_PARSE_IGNORE_ENC. The
 * page is read as the UTF-8 its prefix names, and a charset the page itself
 * declares is not taken: libxml 2.9 would decode the rest of the page anew
 * from that point, and a charset such as UTF-7 or UTF-16 reads tags from
 * bytes that hold no "<", so the parser would not read what the attribute
 * count read. libxml 2.14 and newer already keep the prefix's UTF-8.
 */
define('PROVISION_STATIC_HTML_OPTIONS', 0x200000);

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
 *
 * @param bool $user_list
 *   Whether the site keeps everything below /user for listed addresses; its
 *   copy holds no page from there either, nor from /user after a language
 *   prefix, which the site's own list leaves open.
 */
function provision_static_never_rules($user_list = FALSE) {
  $rules = array(
    'login' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?user(?:/(?:login|register|password|logout|reset)(?:/|$)|/?$)#i',
    'admin' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?admin(?:/|$)#i',
    'form' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?(?:node/add(?:/|$)|(?:node|comment|taxonomy/term|user|media|block)/\d+/(?:edit|delete|revisions)(?:/|$)|comment/reply/)#i',
    'search' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?search(?:/|$)#i',
    'script' => '#\.(?:php[0-9]?|phtml|phar)(?:/|$)#i',
    'batch' => '#^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?(?:batch|system/ajax|views/ajax)(?:/|$)#i',
    'dotfile' => '#(?:^|/)\.(?!well-known(?:/|$))#',
  );
  if ($user_list) {
    $rules['user-list'] = '#^/+(?:[a-z]{2}(?:-[a-z]{2,4})?/+)?user(?:/|$)#i';
  }
  return $rules;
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
  // Counted as stored: an encoded slash is a folder there too.
  if (count(explode('/', trim(rawurldecode($path), '/'))) > PROVISION_STATIC_MAX_DEPTH) {
    return array(FALSE, 'too-deep');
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
  foreach (provision_static_never_rules(!empty($conf['user_list'])) as $rule => $re) {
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
 * Whether a stored name is one Drush loads as a command file (.drush.inc,
 * .drush<N>.inc).
 */
function provision_static_drush_name($name) {
  return (bool) preg_match('/\.drush[0-9]*\.inc$/iD', (string) $name);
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
 *
 * A url() or an @import is found by a plain search and its pattern tried
 * only where it starts: searched for by the pattern alone, the time grows
 * with the text on each call where there is no pattern compiler. No further
 * than $max + 1 links: a caller that gets more than $max knows the limit
 * was reached.
 */
function provision_static_css_links($css, $max = PROVISION_STATIC_LINKS_MAX) {
  $out = array();
  $css = (string) $css;
  // A lowered copy searched by strpos(): stripos() from an offset copies the
  // whole text on each call in older PHP.
  $lc = strtolower($css);
  $at = 0;
  while (count($out) <= $max && ($p = strpos($lc, 'url(', $at)) !== FALSE) {
    $at = $p + 4;
    if (!preg_match('/\Gurl\(\s*(?:"([^"]*)"|\'([^\']*)\'|([^\'"()\s]+))\s*\)/i', $css, $m, PREG_OFFSET_CAPTURE, $p)) {
      continue;
    }
    $at = $p + strlen($m[0][0]);
    if (isset($m[3]) && $m[3][1] >= 0) {
      $u = $m[3][0];
    }
    elseif (isset($m[2]) && $m[2][1] >= 0) {
      $u = $m[2][0];
    }
    else {
      $u = $m[1][0];
    }
    if ($u !== '' && strncasecmp($u, 'data:', 5) !== 0) {
      $out[] = array($u, 'css-url');
    }
  }
  $at = 0;
  while (count($out) <= $max && ($p = strpos($lc, '@import', $at)) !== FALSE) {
    $at = $p + 7;
    if (!preg_match('/\G@import\s+([\'"])([^\'"]+)\1/i', $css, $m, PREG_OFFSET_CAPTURE, $p)) {
      continue;
    }
    $at = $p + strlen($m[0][0]);
    $out[] = array($m[2][0], 'css-import');
  }
  return $out;
}

/**
 * The addresses of a srcset value.
 */
function provision_static_srcset($v, $max = PROVISION_STATIC_LINKS_MAX) {
  $out = array();
  $max = max(0, (int) $max);
  // At most $max + 1 candidates are split off: the rest of a long list stays
  // in the last piece, which is dropped unread.
  $parts = preg_split('/,\s+/', trim((string) $v), $max + 2);
  if (count($parts) > $max + 1) {
    array_pop($parts);
  }
  foreach ($parts as $part) {
    $u = preg_split('/\s+/', trim($part), 2);
    if ($u[0] !== '') {
      $out[] = $u[0];
    }
  }
  return $out;
}

/**
 * The addresses a sitemap, a sitemap index or a robots file names.
 *
 * Read one match at a time, no further than $max + 1 addresses: a caller
 * that gets more than $max knows the limit was reached.
 */
function provision_static_sitemap_links($body, $ctype, $max = PROVISION_STATIC_SITEMAP_LINKS) {
  $out = array();
  $body = (string) $body;
  if (stripos($ctype, 'xml') !== FALSE
    && (strpos($body, '<urlset') !== FALSE || strpos($body, '<sitemapindex') !== FALSE)) {
    $at = 0;
    while (count($out) <= $max && preg_match('#<loc>\s*([^<\s]+)\s*</loc>#i', $body, $m, PREG_OFFSET_CAPTURE, $at)) {
      $at = $m[0][1] + strlen($m[0][0]);
      $out[] = array(html_entity_decode($m[1][0], ENT_QUOTES, 'UTF-8'), 'sitemap');
    }
  }
  if (stripos($ctype, 'text/plain') === 0) {
    // Blanks within the line only: a pattern that spans line ends costs time
    // square in a file of empty lines.
    $at = 0;
    while (count($out) <= $max && preg_match('/^[ \t]*Sitemap:[ \t]*(\S+)/mi', $body, $m, PREG_OFFSET_CAPTURE, $at)) {
      $at = $m[0][1] + strlen($m[0][0]);
      $out[] = array($m[1][0], 'sitemap');
    }
  }
  return $out;
}

/**
 * The most attributes one start tag of a page holds, counted no further than
 * $limit + 1.
 *
 * The count is never lower than the parser's. Every "<" followed by a letter
 * starts a tag, in script, style and comment text too, and each start is
 * read on its own: a quoted value read from one start never hides a later
 * one. Each start is read as each libxml line reads a start tag, and the
 * larger count is taken:
 * - libxml 2.14 and newer (the HTML5 tokenizer): blanks are space, tab, LF,
 *   FF and CR. The tag's name runs to a blank, "/" or ">"; between
 *   attributes blanks and "/" are skipped; a name takes its first character
 *   whatever it is, then runs to a blank, "/", "=" or ">"; a value is quoted
 *   only when its first character after "=" and blanks is a quote, and then
 *   runs to the same quote; an unquoted one runs to a blank or ">". A NUL is
 *   an ordinary character.
 * - libxml 2.9: blanks are space, tab, LF and CR. A name is letters, digits
 *   and ":_.-", starting with a letter or ":_.", and at most 100 of them:
 *   the tag's name and each attribute's is the first 100 of its run, and the
 *   rest of a longer run is read again as what follows a name, a name when
 *   it starts as one and skipped text when not. Text that starts no name is
 *   skipped to a blank, ">", "/>" or NUL. After a name whose run ended,
 *   blanks, then "=" and blanks give a value: a quoted one runs to the same
 *   quote, an unquoted one to a blank, ">" or NUL. A NUL, ">" or "/>"
 *   between attributes ends the tag.
 *
 * The text of a script or style element is left out where both lines read it
 * as text: from its start tag's end to the first "</script" or "</style" (any
 * case), or to an earlier place where libxml 2.9 ends it, an end tag of an
 * element it may hold open or a start tag that closes the element, its name
 * read to its first "." (_provision_static_raw_end()). Whether a "<script"
 * opens text depends on each line's state before it (in a comment, an
 * attribute value or a textarea it opens nothing), so a skip starts only
 * while both lines are known to be in their data state: from the page's
 * start, through the constructs both read alike
 * (_provision_static_data_upto()), start tags both end at the same ">" with
 * the same name (of at most 1000 names in all), a title whose first "<"
 * begins "</title>", and a skipped text both lines end at the same
 * "</script>" or "</style>", holding no "<!--". Any other construct, a start
 * tag the two lines end at different bytes, a script or style start with "/"
 * before its ">", a text ended anywhere else, or a NUL anywhere on the page
 * ends the skips for the rest of the page, which is then read in full.
 *
 * The time is linear in the page's length. A reading that comes to a place
 * another reading of the same line passed in the same state (between
 * attributes, or where a quoted value opens) takes the rest of its count
 * from there: each line's memory holds, by place * 4 plus the state (3, 1),
 * the count from there to the tag's end. A later start lies past the next
 * "<", so only places past it are kept: every place for a reading's first
 * 4096, then one in 64, and the memory is cleared when it holds more than
 * 131072 places that can still be reached. The two runs many starts can
 * share (a tag's name in the first reading, skipped text in the second) are
 * measured once. A page that would take more work to count than
 * $most_work, in bytes read, is counted as over the limit; by default that
 * is 32 readings of the page and 1 MiB.
 */
function provision_static_attrs_most($html, $limit = PROVISION_STATIC_ATTRS_MAX, $most_work = NULL) {
  $html = (string) $html;
  $len = strlen($html);
  $limit = max(0, (int) $limit);
  $budget = ($most_work === NULL) ? 32 * $len + 1048576 : (int) $most_work;
  $work = 0;
  $w5 = " \t\n\f\r";
  $w29 = " \t\n\r";
  $nc = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:_.-';
  $m5 = array();
  $m29 = array();
  // Where each reading from a memorised place ends its tag (-1: not at a
  // ">"), kept beside the count.
  $x5 = array();
  $x29 = array();
  $keep = 65536;
  $tag_from = -1;
  $tag_end = -1;
  $skip_from = -1;
  $skip_end = -1;
  $most = 0;
  // Both lines are in their data state at $data_at while $data holds.
  $data = (strpos($html, "\0") === FALSE);
  $data_at = 0;
  $comment_at = -1;
  // Every name libxml 2.9 may hold open while $data holds: those it implies
  // and those of the start tags read since the page's start (a script, style
  // or title closes at its own end tag). Past 1000 names the skips end.
  $open = array('html' => TRUE, 'head' => TRUE, 'body' => TRUE, 'p' => TRUE);
  $lt = -1;
  while (($lt = strpos($html, '<', $lt + 1)) !== FALSE) {
    $s = $lt + 1;
    if ($s >= $len) {
      break;
    }
    $c = $html[$s];
    if (!(($c >= 'a' && $c <= 'z') || ($c >= 'A' && $c <= 'Z'))) {
      continue;
    }
    $next = strpos($html, '<', $s);
    if ($next === FALSE) {
      $next = $len;
    }

    // libxml 2.14 and newer.
    if ($s >= $tag_from && $s <= $tag_end) {
      $i = $tag_end;
      $work -= $tag_end - $s;
    }
    else {
      $i = $s + strcspn($html, $w5 . '/>', $s);
      $tag_from = $s;
      $tag_end = $i;
    }
    $n = 0;
    $end5 = -1;
    $keys = array();
    $before = array();
    $site = 0;
    while (TRUE) {
      $k = $i * 4 + 3;
      if (isset($m5[$k])) {
        $n += $m5[$k];
        $end5 = $x5[$k];
        break;
      }
      if ($i > $next && (++$site <= 4096 || ($site & 63) === 0)) {
        $keys[] = $k;
        $before[] = $n;
      }
      if ($i < $len) {
        $i += strspn($html, $w5 . '/', $i);
      }
      if ($i >= $len || $html[$i] === '>') {
        $end5 = ($i < $len) ? $i : -1;
        break;
      }
      if (++$n > $limit) {
        return $n;
      }
      $i++;
      if ($i < $len) {
        $i += strcspn($html, $w5 . '/=>', $i);
      }
      $j = ($i < $len) ? $i + strspn($html, $w5, $i) : $len;
      if ($j >= $len || $html[$j] !== '=') {
        $i = $j;
        continue;
      }
      $i = $j + 1;
      if ($i < $len) {
        $i += strspn($html, $w5, $i);
      }
      if ($i >= $len) {
        break;
      }
      $q = $html[$i];
      if ($q === '"' || $q === "'") {
        $k = $i * 4 + 1;
        if (isset($m5[$k])) {
          $n += $m5[$k];
          $end5 = $x5[$k];
          break;
        }
        if ($i > $next && (++$site <= 4096 || ($site & 63) === 0)) {
          $keys[] = $k;
          $before[] = $n;
        }
        $e = strpos($html, $q, $i + 1);
        if ($e === FALSE) {
          $i = $len;
          break;
        }
        $i = $e + 1;
      }
      elseif ($q !== '>') {
        $i += strcspn($html, $w5 . '>', $i);
      }
    }
    foreach ($keys as $x => $k) {
      $m5[$k] = $n - $before[$x];
      $x5[$k] = $end5;
    }
    if ($n > $most) {
      $most = $n;
    }
    $work += $i - $s;

    // libxml 2.9.
    $i = $s + strspn($html, $nc, $s, 100);
    $n = 0;
    $end29 = -1;
    $keys = array();
    $before = array();
    $site = 0;
    while ($n <= $limit) {
      $k = $i * 4 + 3;
      if (isset($m29[$k])) {
        $n += $m29[$k];
        $end29 = $x29[$k];
        break;
      }
      if ($i > $next && (++$site <= 4096 || ($site & 63) === 0)) {
        $keys[] = $k;
        $before[] = $n;
      }
      if ($i < $len) {
        $i += strspn($html, $w29, $i);
      }
      if ($i >= $len) {
        break;
      }
      $c = $html[$i];
      if ($c === '>') {
        $end29 = $i;
        break;
      }
      if ($c === "\0") {
        break;
      }
      if ($c === '/' && $i + 1 < $len && $html[$i + 1] === '>') {
        $end29 = $i + 1;
        break;
      }
      if (!(($c >= 'a' && $c <= 'z') || ($c >= 'A' && $c <= 'Z') || $c === '_' || $c === ':' || $c === '.')) {
        // Skipped to a blank, ">", NUL or "/>": no ">" lies before the first
        // blank, ">" or NUL, so a "/>" can only end there.
        if ($i >= $skip_from && $i <= $skip_end) {
          $work -= $skip_end - $i;
          $i = $skip_end;
          continue;
        }
        $skip_from = $i;
        $i += strcspn($html, $w29 . ">\0", $i);
        if ($i < $len && $html[$i] === '>' && $html[$i - 1] === '/') {
          $i--;
        }
        $skip_end = $i;
        continue;
      }
      $e = $i + strspn($html, $nc, $i, 101);
      $n++;
      if ($n > $limit) {
        break;
      }
      if ($e - $i > 100) {
        // The run goes on past this name's 100 characters: no value here,
        // the rest is read from the top.
        $i += 100;
        continue;
      }
      $j = ($e < $len) ? $e + strspn($html, $w29, $e) : $len;
      if ($j >= $len || $html[$j] !== '=') {
        $i = $j;
        continue;
      }
      $i = $j + 1;
      if ($i < $len) {
        $i += strspn($html, $w29, $i);
      }
      if ($i >= $len) {
        break;
      }
      $q = $html[$i];
      if ($q === '"' || $q === "'") {
        $k = $i * 4 + 1;
        if (isset($m29[$k])) {
          $n += $m29[$k];
          $end29 = $x29[$k];
          break;
        }
        if ($i > $next && (++$site <= 4096 || ($site & 63) === 0)) {
          $keys[] = $k;
          $before[] = $n;
        }
        $e = ($i + 1 < $len) ? $i + 1 + strcspn($html, $q . "\0", $i + 1) : $len;
        if ($e >= $len || $html[$e] === "\0") {
          $i = $e;
          break;
        }
        $i = $e + 1;
      }
      else {
        $i += strcspn($html, $w29 . ">\0", $i);
      }
    }
    if ($n > $limit) {
      return $n;
    }
    foreach ($keys as $x => $k) {
      $m29[$k] = $n - $before[$x];
      $x29[$k] = $end29;
    }
    if ($n > $most) {
      $most = $n;
    }
    $work += $i - $s;

    // Where both lines are in their data state, this start is a tag on both:
    // the first "<" at or past $data_at.
    $jump = -1;
    if ($data && $lt >= $data_at) {
      $data = _provision_static_data_upto($html, $data_at, $lt);
    }
    if ($data && $lt >= $data_at) {
      $name = strtolower(substr($html, $s, $tag_end - $s));
      if ($end5 < 0 || $end5 !== $end29 || $name !== strtolower(substr($html, $s, strspn($html, $nc, $s, 100)))) {
        $data = FALSE;
      }
      elseif (($name === 'script' || $name === 'style') && $html[$end5 - 1] !== '/') {
        // Both lines read on as text to the page's end, or at least to the
        // place _provision_static_raw_end() gives.
        $end = _provision_static_raw_end($html, $end5 + 1, $name, $open, $nc);
        if ($end === FALSE) {
          return $most;
        }
        list($close, $both) = $end;
        if ($comment_at !== FALSE && $comment_at <= $end5) {
          $comment_at = strpos($html, '<!--', $end5 + 1);
        }
        // Both lines are in their data state past the element's end only if
        // both end it there with "</script>" or "</style>" and the text
        // holds no "<!--".
        $after = $close + 2 + strlen($name);
        if ($both && $after < $len && $html[$after] === '>' && ($comment_at === FALSE || $comment_at > $close)) {
          $data_at = $after + 1;
        }
        else {
          $data = FALSE;
        }
        // The next start read is the first at or past that place.
        $jump = $close - 1;
      }
      elseif ($name === 'title' && $html[$end5 - 1] !== '/') {
        $close = strpos($html, '<', $end5 + 1);
        if ($close !== FALSE && strcasecmp(substr($html, $close, 8), '</title>') === 0) {
          $data_at = $close + 8;
        }
        else {
          $data = FALSE;
        }
      }
      elseif (in_array($name, array('script', 'style', 'title', 'textarea', 'xmp', 'iframe', 'noembed', 'noframes', 'noscript', 'plaintext', 'template'), TRUE)) {
        $data = FALSE;
      }
      elseif (!isset($open[$name]) && count($open) >= 1000) {
        $data = FALSE;
        $open = array();
      }
      else {
        $open[$name] = TRUE;
        $data_at = $end5 + 1;
      }
    }

    if ($work > $budget) {
      return $limit + 1;
    }
    if (count($m5) + count($m29) > $keep) {
      $keep = _provision_static_attrs_trim($m5, $m29, $x5, $x29, $s * 4);
    }
    if ($jump >= 0) {
      $lt = $jump;
    }
  }
  return $most;
}

/**
 * Moves $at, a place where both libxml lines are in their data state, past
 * each construct that starts before $upto and that both lines read alike to
 * the same end:
 * - a "<" followed by a blank or a digit (text);
 * - an end tag, "</" and a letter, with no quote or "<" before its first ">";
 * - a comment, "<!--" to its first "-->", whose text does not start with ">"
 *   or "->" and holds no "--!>";
 * - a doctype, "<!DOCTYPE" in any case, whose text to its first ">" holds no
 *   "<", no "'" and an even number of '"'.
 *
 * @return bool
 *   FALSE at the first other construct: the place is then not known.
 */
function _provision_static_data_upto($html, &$at, $upto) {
  $len = strlen($html);
  while (($p = strpos($html, '<', $at)) !== FALSE && $p < $upto) {
    $c = ($p + 1 < $len) ? $html[$p + 1] : '';
    if ($c === ' ' || $c === "\t" || $c === "\n" || $c === "\r" || ($c >= '0' && $c <= '9')) {
      $at = $p + 1;
      continue;
    }
    $d = ($p + 2 < $len) ? $html[$p + 2] : '';
    if ($c === '/' && (($d >= 'a' && $d <= 'z') || ($d >= 'A' && $d <= 'Z'))) {
      $e = strpos($html, '>', $p + 2);
      if ($e === FALSE || strcspn($html, "\"'<", $p + 2, $e - $p - 2) < $e - $p - 2) {
        return FALSE;
      }
      $at = $e + 1;
      continue;
    }
    if ($c === '!' && substr($html, $p, 4) === '<!--') {
      $e = strpos($html, '-->', $p + 4);
      if ($e === FALSE) {
        return FALSE;
      }
      $text = substr($html, $p + 4, $e - $p - 4);
      if (($text !== '' && ($text[0] === '>' || strncmp($text, '->', 2) === 0)) || strpos($text, '--!>') !== FALSE) {
        return FALSE;
      }
      $at = $e + 3;
      continue;
    }
    if ($c === '!' && strcasecmp(substr($html, $p + 2, 7), 'DOCTYPE') === 0) {
      $e = strpos($html, '>', $p + 9);
      if ($e === FALSE) {
        return FALSE;
      }
      $text = substr($html, $p + 9, $e - $p - 9);
      if (strpbrk($text, "<'") !== FALSE || substr_count($text, '"') % 2) {
        return FALSE;
      }
      $at = $e + 1;
      continue;
    }
    return FALSE;
  }
  return TRUE;
}

/**
 * Where the text of a script or style element named $name, from $from, ends
 * at the earliest on either libxml line.
 *
 * libxml 2.14 and newer end it at the first "</" followed by $name in any
 * case. libxml 2.9 reads on from $from, and at each place it reads on:
 * - "</" and a name: its own name, or that of an element it may hold open
 *   ($open), ends the text; any other end tag it passes over to its first
 *   ">", and reads on from there;
 * - "</" and no name: it drops the two bytes and reads on after them;
 * - a start tag that closes a script or a style element (noscript, body,
 *   frameset; its name read to its first ".") ends the text;
 * - anything else is text to the next "</" and a letter, where it reads on.
 *
 * @return array|false
 *   FALSE where neither line ends it: both read text to the page's end. Else
 *   the place it ends, and whether both lines end it there, with an end tag
 *   of its own name.
 */
function _provision_static_raw_end($html, $from, $name, $open, $nc) {
  $len = strlen($html);
  $n = strlen($name);
  $end = $from;
  while (($end = strpos($html, '</', $end)) !== FALSE && strncasecmp((string) substr($html, $end + 2, $n), $name, $n) !== 0) {
    $end++;
  }
  $closes = array('noscript' => TRUE, 'body' => TRUE, 'frameset' => TRUE);
  // libxml 2.9 reads a closer's name to its first ".", unlike a tag's name.
  $cn = str_replace('.', '', $nc);
  $at = $from;
  while ($end === FALSE || $at <= $end) {
    // Where libxml 2.9 reads on, "</" is read as an end tag whatever follows
    // it: one whose name starts with "_", ":" or "." is passed over to its
    // first ">", and "</" with no name is dropped. It reads on again there.
    $d = ($at + 2 < $len && $html[$at] === '<' && $html[$at + 1] === '/') ? $html[$at + 2] : 'a';
    if (!(($d >= 'a' && $d <= 'z') || ($d >= 'A' && $d <= 'Z'))) {
      if ($d === '_' || $d === ':' || $d === '.') {
        $at = strpos($html, '>', $at + 2);
        if ($at === FALSE) {
          break;
        }
        $at++;
      }
      else {
        $at += 2;
      }
      continue;
    }
    if ($at + 1 < $len && $html[$at] === '<' && isset($closes[strtolower(substr($html, $at + 1, strspn($html, $cn, $at + 1, 100)))])) {
      return array($at, FALSE);
    }
    $c = $at;
    while (($c = strpos($html, '</', $c)) !== FALSE) {
      $d = ($c + 2 < $len) ? $html[$c + 2] : '';
      if (($d >= 'a' && $d <= 'z') || ($d >= 'A' && $d <= 'Z')) {
        break;
      }
      $c++;
    }
    if ($c === FALSE || ($end !== FALSE && $c > $end)) {
      break;
    }
    $tag = strtolower(substr($html, $c + 2, strspn($html, $nc, $c + 2, 100)));
    if ($tag === $name || isset($open[$tag])) {
      return array($c, $c === $end && $tag === $name);
    }
    $at = strpos($html, '>', $c);
    if ($at === FALSE) {
      break;
    }
    $at++;
  }
  return ($end === FALSE) ? FALSE : array($end, FALSE);
}

/**
 * Cut the two readings' memories, and the tag ends kept beside them, to the
 * places a later start can reach, at or past key $from; to none when more
 * than 131072 are left.
 *
 * @return int
 *   How many places they may hold before the next cut: twice what is left,
 *   at least 65536.
 */
function _provision_static_attrs_trim(&$m5, &$m29, &$x5, &$x29, $from) {
  $m5 = _provision_static_attrs_from($m5, $from);
  $m29 = _provision_static_attrs_from($m29, $from);
  if (count($m5) + count($m29) > 131072) {
    $m5 = array();
    $m29 = array();
  }
  $x5 = array_intersect_key($x5, $m5);
  $x29 = array_intersect_key($x29, $m29);
  return max(65536, 2 * (count($m5) + count($m29)));
}

/**
 * The entries of a reading's memory at or past a key.
 */
function _provision_static_attrs_from($memo, $from) {
  $out = array();
  foreach ($memo as $k => $v) {
    if ($k >= $from) {
      $out[$k] = $v;
    }
  }
  return $out;
}

/**
 * The first and last element of a query's result, or FALSE when it is empty.
 */
function _provision_static_head_run($list) {
  if (!$list || !$list->length) {
    return FALSE;
  }
  return array($list->item(0), $list->item($list->length - 1));
}

/**
 * Whether $n is in the run $skip, which a later query in document order
 * meets as one unbroken stretch: from the node that is its first element to
 * the node that is its last. $in says the stretch has begun; past its last
 * element $skip is cleared, so the rest is read.
 */
function _provision_static_head_skip(&$skip, &$in, $n) {
  if (!$skip) {
    return FALSE;
  }
  if (!$in) {
    if (!$n->isSameNode($skip[0])) {
      return FALSE;
    }
    $in = TRUE;
  }
  if ($n->isSameNode($skip[1])) {
    $skip = NULL;
  }
  return TRUE;
}

/**
 * The links of a page, and what else the report counts on it.
 *
 * @return array
 *   'links': array of array(raw link, kind); 'base': the address relative
 *   links resolve against (a <base> element wins); 'forms': array of
 *   array(form id, action); 'title': the page's title; 'lang': its
 *   <html lang>; 'ajax': whether the page names the site's AJAX paths;
 *   'attrs': TRUE when an element holds more than PROVISION_STATIC_ATTRS_MAX
 *   attributes, and the page was not parsed; 'srcset': TRUE when a srcset
 *   list holds more than PROVISION_STATIC_LINKS_MAX candidates.
 */
function provision_static_html_links($html, $page) {
  $result = array('links' => array(), 'base' => $page, 'forms' => array(), 'title' => '', 'lang' => '', 'ajax' => FALSE, 'attrs' => FALSE, 'srcset' => FALSE);
  if (provision_static_attrs_most($html) > PROVISION_STATIC_ATTRS_MAX) {
    $result['attrs'] = TRUE;
    return $result;
  }
  $doc = new DOMDocument();
  $prev = libxml_use_internal_errors(TRUE);
  $loaded = $doc->loadHTML('<?xml encoding="UTF-8">' . $html, PROVISION_STATIC_HTML_OPTIONS);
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
  // Links are taken up to PROVISION_STATIC_LINKS_MAX + 1, so the caller
  // knows when the limit was reached; the rest of the page is not walked.
  $max = PROVISION_STATIC_LINKS_MAX;
  $out = array();
  // One query each: a union of queries costs time that grows faster than
  // the page. The head's links come first, so a page past the limit keeps
  // its style sheets and scripts: its <link> elements, then its src links
  // and its <style> sheets. Only the first head is read there: the parser
  // keeps every further <head> tag as one more head, and a query from many
  // heads costs time that grows faster than the page. The first head's
  // elements are one unbroken run, in document order, of the later query
  // with the same attribute; that run is passed over there, from its first
  // element to its last, and nothing else is.
  $runs = array();
  $attrs = array(
    array('href', '//link[@href]', ''),
    array('src', '(//head)[1]//*[@src]', 'src'),
    array('', '(//head)[1]//style', 'style'),
    array('href', '//a[@href]', ''),
    array('href', '//area[@href]', ''),
    array('src', '//*[@src]', 'src'),
    array('poster', '//*[@poster]', ''),
    array('data', '//object[@data]', ''),
  );
  foreach ($attrs as $aq) {
    $at = $aq[0];
    $list = $xp->query($aq[1]);
    $skip = NULL;
    if ($aq[2] !== '' && isset($runs[$aq[2]])) {
      $skip = $runs[$aq[2]];
    }
    elseif ($aq[2] !== '') {
      $runs[$aq[2]] = _provision_static_head_run($list);
    }
    $in = FALSE;
    $full = FALSE;
    foreach ($list as $n) {
      if (count($out) > $max) {
        $full = TRUE;
        break;
      }
      if (_provision_static_head_skip($skip, $in, $n)) {
        continue;
      }
      if ($at === '') {
        foreach (provision_static_css_links($n->textContent, $max - count($out)) as $l) {
          $out[] = array($l[0], 'style-el');
        }
        continue;
      }
      $tag = provision_static_kind_word($n->nodeName, 16);
      $kind = $tag . '@' . $at;
      if ($tag === 'link') {
        $kind .= ':' . provision_static_kind_word($n->getAttribute('rel'));
      }
      $out[] = array($n->getAttribute($at), $kind);
    }
    // A query's list holds an object for each element it found: it is let
    // go before the next list is built, as a loop's own list would be.
    unset($list);
    if ($full) {
      break;
    }
  }
  foreach ($xp->query('//*[@srcset]') as $n) {
    if (count($out) > $max) {
      break;
    }
    $list = provision_static_srcset($n->getAttribute('srcset'), $max);
    $result['srcset'] = $result['srcset'] || count($list) > $max;
    foreach (array_slice($list, 0, $max + 1 - count($out)) as $u) {
      $out[] = array($u, provision_static_kind_word($n->nodeName, 16) . '@srcset');
    }
  }
  // The usual lazy-loading attributes.
  $lazy = array('data-src', 'data-lazy-src', 'data-original', 'data-bg', 'data-background', 'data-background-image', 'data-full-src', 'data-hi-res-src');
  foreach ($lazy as $at) {
    foreach ($xp->query('//*[@' . $at . ']') as $n) {
      if (count($out) > $max) {
        break 2;
      }
      $v = trim($n->getAttribute($at));
      $v = preg_replace('/^url\(([\'"]?)(.*)\1\)$/D', '$2', $v);
      $out[] = array($v, 'lazy@' . $at);
    }
  }
  foreach (array('data-srcset', 'data-lazy-srcset') as $at) {
    foreach ($xp->query('//*[@' . $at . ']') as $n) {
      if (count($out) > $max) {
        break 2;
      }
      $list = provision_static_srcset($n->getAttribute($at), $max);
      $result['srcset'] = $result['srcset'] || count($list) > $max;
      foreach (array_slice($list, 0, $max + 1 - count($out)) as $u) {
        $out[] = array($u, 'lazy@' . $at);
      }
    }
  }
  foreach ($xp->query('//*[@style]') as $n) {
    if (count($out) > $max) {
      break;
    }
    foreach (provision_static_css_links($n->getAttribute('style'), $max - count($out)) as $l) {
      $out[] = array($l[0], 'style-attr');
    }
  }
  $skip = isset($runs['style']) ? $runs['style'] : NULL;
  $in = FALSE;
  foreach ($xp->query('//style') as $n) {
    if (count($out) > $max) {
      break;
    }
    if (_provision_static_head_skip($skip, $in, $n)) {
      continue;
    }
    foreach (provision_static_css_links($n->textContent, $max - count($out)) as $l) {
      $out[] = array($l[0], 'style-el');
    }
  }
  // Forms are counted up to the same limit: a page of bare form tags would
  // otherwise hold a row in memory for every six bytes.
  foreach ($xp->query('//form') as $f) {
    if (count($result['forms']) > $max) {
      break;
    }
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
