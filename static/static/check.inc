<?php
/**
 * @file
 * The completeness check of a static copy.
 *
 * Run at the end of every complete run, and again by the cutover before it
 * deletes anything:
 *   1. every starting point (the front page, each sitemap address, each
 *      published node from the database) is in the copy, or listed with the
 *      status the site gave: shown, never enforced, since an address can be
 *      gone from the site too;
 *   2. every link to the site's own name in a stored page or style sheet
 *      leads to a file the copy's vhost serves, or is in the report under
 *      the rule that left it out (a refusal, a failure, a redirect);
 *   3. a sample of addresses answers alike at the copy and at the site:
 *      same status, same kind of content, same title;
 *   4. the docroot holds nothing outside its rules: no link, no .php, no
 *      dot file, no name the bounds refuse, nothing but files and folders.
 *
 * The copy's index (record/copy/) is what a complete run left of its state:
 * stored.tsv, failed.tsv, redirects.tsv, refused.tsv, starts.tsv. A body the
 * check reads is the task's own answer file (provision_static_ask()) or a
 * stored file whose name is proven again here. PHP 5.6 floor.
 */

require_once dirname(__FILE__) . '/fetch.inc';

/**
 * The first column of an index file, as a set.
 */
function provision_static_index_keys($dir, $name) {
  $set = array();
  foreach (provision_static_lines($dir, $name) as $line) {
    $set[(string) strtok($line, "\t")] = $line;
  }
  return $set;
}

/**
 * Point 1: every starting point has an answer.
 */
function provision_static_check_starts($index) {
  $stored = provision_static_index_keys($index, 'stored.tsv');
  $failed = provision_static_index_keys($index, 'failed.tsv');
  $redirects = provision_static_index_keys($index, 'redirects.tsv');
  $starts = array();
  foreach (provision_static_lines($index, 'starts.tsv') as $line) {
    $c = explode("\t", $line);
    $starts[$c[0]] = isset($c[1]) ? $c[1] : '';
  }
  $missing = array();
  foreach ($starts as $key => $kind) {
    if (isset($stored[$key])) {
      continue;
    }
    if (isset($failed[$key])) {
      $c = explode("\t", $failed[$key]);
      $missing[] = $key . ' (' . $kind . ', status ' . (isset($c[1]) ? $c[1] : '?') . ')';
    }
    elseif (isset($redirects[$key])) {
      $c = explode("\t", $redirects[$key]);
      $missing[] = $key . ' (' . $kind . ', redirect ' . (isset($c[1]) ? $c[1] : '?') . ')';
    }
    else {
      $missing[] = $key . ' (' . $kind . ', not asked)';
    }
  }
  return array(
    'result' => $missing ? 'shown' : 'pass',
    'count' => count($starts),
    'missing' => count($missing),
    'list' => array_slice($missing, 0, 50),
  );
}

/**
 * Point 2: every link of the copy leads somewhere, or is reported.
 *
 * The stored pages and style sheets are read again from the docroot, each
 * against the address it was stored from, and every link to the site's own
 * name that the rules take must be served by the copy's vhost
 * (provision_static_served_names()) or be in the index as failed, redirected
 * or left beyond a bound.
 */
function provision_static_check_links($html, $index, $state_overflow, $rules, $seconds) {
  $deadline = time() + (int) $seconds;
  $failed = provision_static_index_keys($index, 'failed.tsv');
  $redirects = provision_static_index_keys($index, 'redirects.tsv');
  $overflow = array();
  foreach ($state_overflow as $line) {
    $overflow[(string) strtok($line, "\t")] = 1;
  }
  $base_url = $rules['scheme'] . '://' . $rules['host'];
  $unresolved = array();
  $judged = array();
  $pages = 0;
  foreach (provision_static_lines($index, 'stored.tsv') as $line) {
    $c = explode("\t", $line);
    if (count($c) < 6) {
      continue;
    }
    $ctype = $c[3];
    if (stripos($ctype, 'text/html') !== 0 && stripos($ctype, 'text/css') !== 0) {
      continue;
    }
    if (!provision_static_name_safe($c[5])) {
      $unresolved[$c[0] . ' (stored name refused)'] = 1;
      continue;
    }
    $file = $html . '/' . $c[5];
    if (time() > $deadline) {
      return array('result' => 'not-judged', 'pages' => $pages, 'unresolved' => count($unresolved), 'list' => array_slice(array_keys($unresolved), 0, 50));
    }
    if (!is_file($file) || is_link($file)) {
      $unresolved[$c[0] . ' (stored file missing)'] = 1;
      continue;
    }
    $pages++;
    $page = $base_url . $c[1];
    $body = (string) @file_get_contents($file);
    if (stripos($ctype, 'text/html') === 0) {
      $read = provision_static_html_links($body, $page);
      $links = $read['links'];
      $base = $read['base'];
    }
    else {
      $links = provision_static_css_links($body);
      $base = $page;
    }
    foreach ($links as $l) {
      $abs = provision_static_resolve($l[0], $base);
      if ($abs === FALSE) {
        continue;
      }
      $r = provision_static_rule($abs, $l[0], $rules);
      if ($r[0] === FALSE) {
        continue;
      }
      $key = $r[0];
      if (isset($judged[$key])) {
        continue;
      }
      $judged[$key] = 1;
      if (isset($failed[$key]) || isset($redirects[$key]) || isset($overflow[$key])) {
        continue;
      }
      $served = FALSE;
      foreach (provision_static_served_names($key) as $name) {
        if (is_file($html . '/' . $name) && !is_link($html . '/' . $name)) {
          $served = TRUE;
          break;
        }
      }
      if (!$served) {
        $unresolved[$key . ' (on ' . $c[1] . ')'] = 1;
      }
    }
  }
  return array(
    'result' => $unresolved ? 'fail' : 'pass',
    'pages' => $pages,
    'unresolved' => count($unresolved),
    'list' => array_slice(array_keys($unresolved), 0, 50),
  );
}

/**
 * Point 4: nothing in the docroot outside its rules.
 */
function provision_static_check_tree($html, $rules) {
  $bad = array();
  $count = 0;
  if (!is_dir($html) || is_link($html)) {
    return array('result' => 'fail', 'entries' => 0, 'bad' => 1, 'list' => array('the docroot is missing or is a link'));
  }
  $it = new RecursiveIteratorIterator(
    new RecursiveDirectoryIterator($html, FilesystemIterator::SKIP_DOTS),
    RecursiveIteratorIterator::SELF_FIRST);
  foreach ($it as $entry) {
    $count++;
    $rel = substr($entry->getPathname(), strlen($html) + 1);
    $why = '';
    if ($entry->isLink()) {
      $why = 'a link';
    }
    elseif (!$entry->isDir() && !$entry->isFile()) {
      $why = 'neither a file nor a folder';
    }
    elseif (preg_match('#\.(?:php\d?|phtml|phar)$#iD', $rel)) {
      $why = 'a PHP file';
    }
    elseif (preg_match('#(?:^|/)\.(?!well-known(?:/|$))#', $rel)) {
      $why = 'a dot file';
    }
    elseif (strlen($rel) + 1 > $rules['max_len'] + 11) {
      // A page's stored name is its path plus "/index.html", or, for
      // "?page=N", plus "/index.page-N.html" in place of the query: at
      // most eleven bytes longer than the longest address the rules take.
      $why = 'a name longer than the bound';
    }
    elseif (!preg_match('//u', $rel)) {
      $why = 'a name that is not valid UTF-8';
    }
    else {
      foreach (explode('/', $rel) as $seg) {
        if (strlen($seg) > $rules['max_seg']) {
          $why = 'a segment longer than the bound';
          break;
        }
      }
    }
    if ($why !== '') {
      $bad[] = $rel . ' (' . $why . ')';
    }
  }
  return array(
    'result' => $bad ? 'fail' : 'pass',
    'entries' => $count,
    'bad' => count($bad),
    'list' => array_slice($bad, 0, 50),
  );
}

/**
 * Point 3: a sample answers alike at the copy and at the site.
 *
 * @param array $live
 *   The site's door (provision_static_curl_head()).
 * @param array $copy
 *   The copy's door, at whatever name it answers now.
 * @param array $addresses
 *   The sample, the front page first.
 * @param string $scratch
 *   A private scratch folder, removed after.
 */
function provision_static_check_sample($live, $copy, $addresses, $scratch) {
  $addresses = array_values(array_unique($addresses));
  if (!provision_static_mkdir($scratch, 0700)) {
    return array('result' => 'not-judged', 'asked' => 0, 'differ' => 0, 'list' => array());
  }
  $a = provision_static_ask($live, $addresses, $scratch . '/live');
  $b = provision_static_ask($copy, $addresses, $scratch . '/copy');
  $diff = array();
  foreach ($addresses as $i => $address) {
    $la = isset($a[$i]) ? $a[$i] : array(0, '', '');
    $lb = isset($b[$i]) ? $b[$i] : array(0, '', '');
    $why = array();
    if ($la[0] !== $lb[0]) {
      $why[] = 'status ' . $la[0] . ' at the site, ' . $lb[0] . ' at the copy';
    }
    elseif (provision_static_ctype_family($la[1]) !== provision_static_ctype_family($lb[1])) {
      $why[] = 'type ' . $la[1] . ' at the site, ' . $lb[1] . ' at the copy';
    }
    elseif ($la[0] === 200 && $la[1] === 'text/html') {
      $ta = provision_static_text_cut(provision_static_title_of($la[2]), 200);
      $tb = provision_static_text_cut(provision_static_title_of($lb[2]), 200);
      if ($ta !== $tb) {
        $why[] = 'title "' . $ta . '" at the site, "' . $tb . '" at the copy';
      }
    }
    if ($why) {
      $diff[] = $address . ': ' . implode('; ', $why);
    }
  }
  provision_static_rmtree($scratch);
  return array(
    'result' => $diff ? 'fail' : 'pass',
    'asked' => count($addresses),
    'differ' => count($diff),
    'list' => array_slice($diff, 0, 50),
  );
}

/**
 * The sample of point 3: the front page, starting points and stored pages.
 */
function provision_static_sample($index, $size) {
  $out = array('/');
  $starts = array();
  foreach (provision_static_lines($index, 'starts.tsv') as $line) {
    $starts[(string) strtok($line, "\t")] = 1;
  }
  $stored = array();
  foreach (provision_static_lines($index, 'stored.tsv') as $line) {
    $c = explode("\t", $line);
    if (count($c) >= 4 && $c[2] === '200') {
      $stored[$c[0]] = $c[1];
    }
  }
  foreach (array_keys($starts) as $key) {
    if (count($out) >= max(2, (int) ($size / 2))) {
      break;
    }
    if (isset($stored[$key])) {
      $out[] = $stored[$key];
    }
  }
  $rest = array_values($stored);
  if ($rest) {
    // A fixed order per copy, so two checks of one copy ask the same set.
    mt_srand(crc32(implode('', array_slice($rest, 0, 10))));
    $picks = min(count($rest), max(0, $size - count($out)));
    for ($i = 0; $i < $picks * 3 && count($out) < $size; $i++) {
      $out[] = $rest[mt_rand(0, count($rest) - 1)];
      $out = array_values(array_unique($out));
    }
    mt_srand();
  }
  return array_slice($out, 0, $size);
}
