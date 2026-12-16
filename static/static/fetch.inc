<?php
/**
 * @file
 * The fetch loop of a static copy.
 *
 * The copy is made from the pages a visitor without a login gets, through
 * the box's own vhost: rounds of one curl process each, pinned to loopback
 * with --connect-to and sending the site's own name and scheme, one request
 * at a time at idle priority. After each part of a round the reader
 * (reader.inc) stores the answers and takes the links out of the pages and
 * style sheets; the new addresses form the next round. The number of rounds
 * is the depth bound, so a link that leads into itself ends by construction.
 *
 * Everything a run knows lives in its state folder under the site's record/
 * (never served, mode 0700): the addresses seen, the queue of each round and
 * how far it got, what was stored, refused and failed. A run that reaches a
 * bound keeps it, and the next run goes on from there. The answers go into
 * a staging folder beside the docroot, which takes the docroot's place in
 * one move only when a run is complete.
 *
 * PHP 5.6 floor.
 */

require_once dirname(__FILE__) . '/reader.inc';

/**
 * The agent name every request sends. It holds none of the tokens BOA's
 * bot, crawler and AI maps refuse, so the site's log shows the copy being
 * made, under its own name.
 */
define('PROVISION_STATIC_AGENT', 'BOA-static-copy/1.0');

/**
 * The bounds of a run, with their defaults.
 */
function provision_static_default_bounds() {
  return array(
    // Rounds: ends any loop.
    'depth' => 15,
    // Addresses taken in all.
    'max_items' => 200000,
    // Seconds one run may take.
    'max_seconds' => 7200,
    // The longest address, path and query, and the longest path segment.
    'max_len' => 1024,
    'max_seg' => 255,
    // The count of one path segment in an address that refuses it.
    'max_repeat' => 3,
    // Requests per curl process: the space, the time and the load are
    // checked between two of them.
    'chunk' => 500,
    // Free space kept on the account's disk, in MB, at least 5% of it.
    'margin_mb' => 1024,
    // The one-minute load per CPU above which the fetch pauses: the level
    // where BOA's own load guard starts to act.
    'load_per_cpu' => 2.1,
    // Addresses asked of both the copy and the site by the check.
    'sample' => 100,
    // Seconds the check may take to read the copy's links again.
    'check_seconds' => 1800,
  );
}

/**
 * The bounds for a site.
 *
 * The defaults, then the host's /data/conf/static-copy.ini (its keys at the
 * top, then those of the section named after the site), then the command's
 * --static-<bound> options. A value that is not a positive number is passed
 * over: a bad line never disables a bound.
 */
function provision_static_bounds($uri) {
  $bounds = provision_static_default_bounds();
  $file = '/data/conf/static-copy.ini';
  $layers = array();
  if (is_file($file) && is_readable($file)) {
    $ini = @parse_ini_file($file, TRUE, INI_SCANNER_RAW);
    if (is_array($ini)) {
      $layers[] = $ini;
      if (isset($ini[$uri]) && is_array($ini[$uri])) {
        $layers[] = $ini[$uri];
      }
    }
  }
  $options = array();
  foreach (array_keys($bounds) as $key) {
    $value = drush_get_option('static_' . $key, NULL);
    if (!is_null($value)) {
      $options[$key] = $value;
    }
  }
  $layers[] = $options;
  foreach ($layers as $layer) {
    foreach (array_keys($bounds) as $key) {
      if (isset($layer[$key]) && !is_array($layer[$key]) && is_numeric($layer[$key]) && $layer[$key] > 0) {
        $bounds[$key] = $layer[$key] + 0;
      }
    }
  }
  return $bounds;
}

/**
 * The number of CPUs, for the load test.
 */
function provision_static_cpus() {
  static $cpus = NULL;
  if (is_null($cpus)) {
    $info = @file_get_contents('/proc/cpuinfo');
    $cpus = is_string($info) ? preg_match_all('/^processor\s*:/m', $info, $m) : 0;
    if ($cpus < 1) {
      $cpus = 1;
    }
  }
  return $cpus;
}

/**
 * Wait while the box is above the load BOA's guards act on.
 *
 * @return bool
 *   TRUE when the fetch may go on, FALSE when the wait would pass $deadline.
 */
function provision_static_load_wait($bounds, $deadline, $state) {
  $said = FALSE;
  while (TRUE) {
    $avg = @file_get_contents('/proc/loadavg');
    $load = is_string($avg) ? (float) strtok($avg, ' ') : 0.0;
    $held = is_file('/run/max_load.pid') || is_file('/run/critical_load.pid')
      || ($load / provision_static_cpus()) > $bounds['load_per_cpu'];
    if (!$held) {
      return TRUE;
    }
    if (time() + 10 > $deadline) {
      return FALSE;
    }
    if (!$said) {
      provision_static_append($state, 'rounds.log', 'pause load=' . $load . ' at ' . date('c'));
      drush_log(dt('Static copy: the load is @load on @cpus CPUs; the fetch waits until it falls.', array('@load' => $load, '@cpus' => provision_static_cpus())), 'notice');
      $said = TRUE;
    }
    sleep(10);
  }
}

/**
 * The free space a run keeps on the account's disk, in bytes.
 */
function provision_static_margin($path, $bounds) {
  $margin = (float) $bounds['margin_mb'] * 1048576;
  $total = @disk_total_space($path);
  if ($total !== FALSE && $total * 0.05 > $margin) {
    $margin = $total * 0.05;
  }
  return $margin;
}

/**
 * Whether the account's disk still holds more than the margin.
 */
function provision_static_space_ok($path, $bounds) {
  $free = @disk_free_space($path);
  if ($free === FALSE) {
    return TRUE;
  }
  return $free > provision_static_margin($path, $bounds);
}

/**
 * Append one line to a state file.
 */
function provision_static_append($state, $name, $line) {
  file_put_contents($state . '/' . $name, $line . "\n", FILE_APPEND);
}

/**
 * The lines of a state file, empty lines dropped.
 */
function provision_static_lines($state, $name) {
  $file = $state . '/' . $name;
  if (!is_file($file)) {
    return array();
  }
  $lines = file($file, FILE_IGNORE_NEW_LINES);
  return is_array($lines) ? array_values(array_filter($lines, 'strlen')) : array();
}

/**
 * Read and write the run's own position (state/run.ini).
 */
function provision_static_run_read($state) {
  $run = array('round' => 0, 'pos' => 0, 'first_started' => '', 'runs' => 0, 'requests' => 0);
  $file = $state . '/run.ini';
  if (is_file($file)) {
    $ini = @parse_ini_file($file, FALSE, INI_SCANNER_RAW);
    if (is_array($ini)) {
      foreach ($run as $key => $value) {
        if (isset($ini[$key])) {
          $run[$key] = is_int($value) ? (int) $ini[$key] : (string) $ini[$key];
        }
      }
    }
  }
  return $run;
}

function provision_static_run_write($state, $run) {
  $body = '';
  foreach ($run as $key => $value) {
    $body .= $key . ' = "' . str_replace('"', '', (string) $value) . "\"\n";
  }
  file_put_contents($state . '/run.ini.tmp', $body);
  rename($state . '/run.ini.tmp', $state . '/run.ini');
}

/**
 * One counter of the run, kept in state/tally.tsv.
 */
function provision_static_tally(&$tally, $key, $n = 1) {
  $tally[$key] = (isset($tally[$key]) ? $tally[$key] : 0) + $n;
}

/**
 * The run's counters, one "name<TAB>count" line each. Not an ini file: the
 * names hold characters PHP's ini reader refuses in a key (an @ or a colon
 * in "found-by:a@href"), and a refused file reads as no counts at all.
 */
function provision_static_tally_read($state) {
  $tally = array();
  foreach (provision_static_lines($state, 'tally.tsv') as $line) {
    $parts = explode("\t", $line);
    if (count($parts) === 2 && $parts[0] !== '') {
      $tally[$parts[0]] = (int) $parts[1];
    }
  }
  return $tally;
}

function provision_static_tally_write($state, $tally) {
  ksort($tally);
  $body = '';
  foreach ($tally as $key => $value) {
    $body .= str_replace(array("\t", "\n", "\r"), ' ', $key) . "\t" . (int) $value . "\n";
  }
  file_put_contents($state . '/tally.tsv.tmp', $body);
  rename($state . '/tally.tsv.tmp', $state . '/tally.tsv');
}

/**
 * A value for a curl config file, quoted.
 */
function provision_static_curl_quote($value) {
  return '"' . str_replace(array('\\', '"', "\n", "\r"), array('\\\\', '\\"', '', ''), (string) $value) . '"';
}

/**
 * The fixed lines of a curl config: the door, the agent, the limits.
 *
 * @param array $door
 *   'host', 'scheme', 'connect' (host:port:127.0.0.1:port) and 'auth'
 *   ('name:password' of the site's HTTP basic authentication, or '').
 */
function provision_static_curl_head($door) {
  $cfg = array();
  $cfg[] = 'globoff';
  $cfg[] = 'silent';
  $cfg[] = 'show-error';
  $cfg[] = 'max-time = 120';
  $cfg[] = 'connect-timeout = 10';
  $cfg[] = 'proto = "=http,https"';
  $cfg[] = 'user-agent = ' . provision_static_curl_quote(PROVISION_STATIC_AGENT);
  $cfg[] = 'connect-to = ' . provision_static_curl_quote($door['connect']);
  if ($door['scheme'] === 'https') {
    // The certificate is the box's own, asked on loopback.
    $cfg[] = 'insecure';
  }
  if ($door['auth'] !== '') {
    $cfg[] = 'user = ' . provision_static_curl_quote($door['auth']);
  }
  $cfg[] = 'write-out = "%{http_code}\t%{content_type}\t%{size_download}\t%{time_total}\t%{redirect_url}\t%{filename_effective}\n"';
  return $cfg;
}

/**
 * Run one curl process over a config file at idle priority.
 *
 * @return int
 *   The exit code; 128 and above when a signal ended it (BOA's load guard
 *   kills every curl on the box at its critical load).
 */
function provision_static_curl_exec($cfg_file, $log_file, $err_file) {
  $prefix = '';
  if (is_executable('/usr/bin/nice')) {
    $prefix .= '/usr/bin/nice -n 19 ';
  }
  if (is_executable('/usr/bin/ionice')) {
    $prefix .= '/usr/bin/ionice -c3 ';
  }
  $cmd = $prefix . 'curl -K ' . escapeshellarg($cfg_file) . ' > ' . escapeshellarg($log_file) . ' 2> ' . escapeshellarg($err_file);
  $out = array();
  $rc = 0;
  exec($cmd, $out, $rc);
  return (int) $rc;
}

/**
 * Ask a list of addresses once, outside the rounds: the check's sample, the
 * aliases' front pages, the not-found page.
 *
 * @param array $door
 *   As provision_static_curl_head() takes it.
 * @param array $addresses
 *   Addresses (path and query) to ask.
 * @param string $dir
 *   A private scratch folder for the answers.
 *
 * @return array
 *   One row per address that answered: array(code, content type, body
 *   file, redirect target), keyed by its index in $addresses.
 */
function provision_static_ask($door, $addresses, $dir) {
  if (!is_dir($dir) && !@mkdir($dir, 0700, TRUE)) {
    return array();
  }
  $base = $door['scheme'] . '://' . $door['host'];
  $cfg = provision_static_curl_head($door);
  foreach (array_values($addresses) as $i => $address) {
    $cfg[] = 'url = ' . provision_static_curl_quote($base . $address);
    $cfg[] = 'output = ' . provision_static_curl_quote($dir . '/' . $i);
  }
  $cfg_file = $dir . '/ask.cfg';
  file_put_contents($cfg_file, implode("\n", $cfg) . "\n");
  @chmod($cfg_file, 0600);
  provision_static_curl_exec($cfg_file, $dir . '/ask.log', $dir . '/ask.err');
  @unlink($cfg_file);
  $rows = array();
  $log = is_file($dir . '/ask.log') ? file($dir . '/ask.log', FILE_IGNORE_NEW_LINES) : array();
  foreach ((array) $log as $line) {
    $c = explode("\t", $line);
    if (count($c) < 6) {
      continue;
    }
    $rows[(int) basename($c[5])] = array((int) $c[0], (string) $c[1], $c[5], (string) $c[4]);
  }
  return $rows;
}

/**
 * A content type reduced to what a copy can keep: the media type, with the
 * XML and JSON families each read as one.
 */
function provision_static_ctype_family($ctype) {
  $t = strtolower(trim((string) strtok((string) $ctype, ';')));
  if (strpos($t, 'xml') !== FALSE) {
    return 'xml';
  }
  if (strpos($t, 'json') !== FALSE) {
    return 'json';
  }
  return $t;
}

/**
 * The title of an HTML file, or ''.
 */
function provision_static_title_of($file) {
  $head = @file_get_contents($file, FALSE, NULL, 0, 262144);
  if (is_string($head) && preg_match('#<title[^>]*>(.*?)</title>#is', $head, $m)) {
    return trim(preg_replace('/\s+/u', ' ', html_entity_decode(strip_tags($m[1]), ENT_QUOTES, 'UTF-8')));
  }
  return '';
}

/**
 * Remove a folder and everything in it, following no link.
 */
function provision_static_rmtree($path) {
  if (is_link($path) || is_file($path)) {
    return @unlink($path);
  }
  if (!is_dir($path)) {
    return TRUE;
  }
  $it = new RecursiveIteratorIterator(
    new RecursiveDirectoryIterator($path, FilesystemIterator::SKIP_DOTS),
    RecursiveIteratorIterator::CHILD_FIRST);
  foreach ($it as $entry) {
    if ($entry->isDir() && !$entry->isLink()) {
      @rmdir($entry->getPathname());
    }
    else {
      @unlink($entry->getPathname());
    }
  }
  return @rmdir($path);
}

/**
 * Store one answer of a part of a round.
 *
 * @return string
 *   The stored name, or '' when the answer was not stored (the reason is
 *   in the state files).
 */
function provision_static_store($job, $state, $q, $code, $ctype, $size, $redir, $fname, &$tally) {
  $key = $q[0];
  $req = $q[1];
  $from = isset($q[2]) ? $q[2] : '';
  if ($code >= 300 && $code < 400) {
    provision_static_append($state, 'redirects.tsv', $key . "\t" . $code . "\t" . $redir . "\t" . $from);
    return '';
  }
  if ($code != 200) {
    provision_static_append($state, 'failed.tsv', $key . "\t" . $code . "\t" . $from);
    return '';
  }
  $name = provision_static_store_name($key, $ctype);
  if ($name === FALSE) {
    provision_static_append($state, 'refused.tsv', 'no-store-type:' . strtok($ctype, ';') . "\t" . $req . "\t" . $from);
    return '';
  }
  $dest = $job['next'] . '/' . $name;
  $dir = dirname($dest);
  if (!is_dir($dir)) {
    @mkdir($dir, 0755, TRUE);
  }
  if (!is_dir($dir) || is_link($dir)) {
    provision_static_append($state, 'refused.tsv', 'name-taken' . "\t" . $req . "\t" . $name);
    return '';
  }
  if (file_exists($dest) || is_link($dest)) {
    // Another address of the same page (with and without its trailing
    // slash): the copy serves both from the one file.
    provision_static_tally($tally, 'same-name');
    return '';
  }
  if (!@rename($fname, $dest)) {
    provision_static_append($state, 'refused.tsv', 'name-taken' . "\t" . $req . "\t" . $name);
    return '';
  }
  provision_static_append($state, 'stored.tsv', $key . "\t" . $req . "\t" . $code . "\t" . strtok($ctype, ';') . "\t" . $size . "\t" . $name . "\t" . (isset($q[3]) ? $q[3] : $from));
  provision_static_tally($tally, 'stored');
  provision_static_tally($tally, 'bytes', (int) $size);
  return $name;
}

/**
 * Queue one link found on a page, or say why it is left out.
 */
function provision_static_take_link($job, $state, $raw, $kind, $base, $req, &$seen, &$next, &$pmax, &$tally) {
  $abs = provision_static_resolve($raw, $base);
  if ($abs === FALSE) {
    return;
  }
  $r = provision_static_rule($abs, $raw, $job['rules']);
  if ($r[0] === FALSE) {
    if ($r[1] === 'other-host') {
      provision_static_tally($tally, 'other-host-links');
    }
    else {
      provision_static_append($state, 'refused.tsv', $r[1] . "\t" . $raw . "\t" . $req);
    }
    return;
  }
  if ($kind === 'sitemap') {
    provision_static_append($state, 'starts.tsv', $r[0] . "\tsitemap");
  }
  if (isset($seen[$r[0]])) {
    return;
  }
  if (count($seen) >= $job['bounds']['max_items']) {
    provision_static_tally($tally, 'bound:max-items');
    provision_static_append($state, 'overflow.txt', $r[0] . "\t" . $r[1] . "\t" . $req . "\t" . $kind);
    return;
  }
  $seen[$r[0]] = 1;
  provision_static_append($state, 'seen.txt', $r[0]);
  provision_static_tally($tally, 'found-by:' . preg_replace('/:.*$/', '', $kind));
  $next[] = $r[0] . "\t" . $r[1] . "\t" . $req . "\t" . $kind;
  if (preg_match('/^([^?]*)\?page=(\d+)$/', $r[0], $pm)) {
    $pmax[$pm[1]] = max(isset($pmax[$pm[1]]) ? $pmax[$pm[1]] : 0, (int) $pm[2]);
  }
}

/**
 * Read the answers of one part of a round: store them, take their links.
 *
 * @return array
 *   The next round's new lines.
 */
function provision_static_digest($job, $state, $queue, $log_file, &$seen, &$tally) {
  $next = array();
  $pmax = array();
  $base_url = $job['scheme'] . '://' . $job['host'];
  $lines = is_file($log_file) ? file($log_file, FILE_IGNORE_NEW_LINES) : array();
  foreach ((array) $lines as $row) {
    $c = explode("\t", $row);
    if (count($c) < 6) {
      continue;
    }
    list($code, $ctype, $size, $ttot, $redir, $fname) = $c;
    $idx = (int) basename($fname);
    if (!isset($queue[$idx])) {
      continue;
    }
    $q = explode("\t", $queue[$idx]);
    $req = $q[1];
    $page = $base_url . $req;
    provision_static_tally($tally, 'status:' . (int) $code);
    provision_static_tally($tally, 'requests');
    $name = provision_static_store($job, $state, $q, (int) $code, $ctype, $size, $redir, $fname, $tally);
    if (is_file($fname)) {
      @unlink($fname);
    }
    if ((int) $code >= 300 && (int) $code < 400 && $redir !== '') {
      // A redirect to an address of the site is followed in the next round;
      // the redirecting address itself is not in the copy.
      provision_static_take_link($job, $state, $redir, 'redirect', $page, $req, $seen, $next, $pmax, $tally);
      continue;
    }
    if ($name === '') {
      continue;
    }
    $file = $job['next'] . '/' . $name;
    $links = array();
    $base = $page;
    if (stripos($ctype, 'text/html') === 0) {
      $body = (string) @file_get_contents($file);
      $read = provision_static_html_links($body, $page);
      $links = $read['links'];
      $base = $read['base'];
      foreach ($read['forms'] as $form) {
        provision_static_append($state, 'forms.tsv', $form[0] . "\t" . $req . "\t" . $form[1]);
      }
      if ($read['ajax']) {
        provision_static_append($state, 'ajax.txt', $req);
      }
    }
    elseif (stripos($ctype, 'text/css') === 0) {
      $links = provision_static_css_links((string) @file_get_contents($file));
    }
    elseif (stripos($ctype, 'xml') !== FALSE || stripos($ctype, 'text/plain') === 0) {
      $links = provision_static_sitemap_links((string) @file_get_contents($file), $ctype);
    }
    foreach ($links as $l) {
      provision_static_take_link($job, $state, $l[0], $l[1], $base, $req, $seen, $next, $pmax, $tally);
    }
  }
  // Pager expansion: every page of a listing up to the highest one linked,
  // in the same round, so a pager walk does not spend the depth bound.
  foreach ($pmax as $pp => $pn) {
    for ($k = 1; $k <= $pn; $k++) {
      $pk = $pp . '?page=' . $k;
      if (isset($seen[$pk])) {
        continue;
      }
      if (count($seen) >= $job['bounds']['max_items']) {
        provision_static_tally($tally, 'bound:max-items');
        provision_static_append($state, 'overflow.txt', $pk . "\t" . $pk . "\t" . $pp . "\tpager-expand");
        continue;
      }
      $seen[$pk] = 1;
      provision_static_append($state, 'seen.txt', $pk);
      provision_static_tally($tally, 'pager-expanded');
      $next[] = $pk . "\t" . $pk . "\t" . $pp . "\tpager-expand";
    }
  }
  return $next;
}

/**
 * Start a run over: an empty state and an empty staging folder, seeded.
 */
function provision_static_fetch_seed($job, $state) {
  provision_static_rmtree($state);
  provision_static_rmtree($job['next']);
  @mkdir($state, 0700, TRUE);
  @mkdir($job['next'], 0755, TRUE);
  $seen = array();
  $queue = array();
  $base = $job['scheme'] . '://' . $job['host'] . '/';
  foreach ($job['seeds'] as $seed) {
    $abs = provision_static_resolve($seed[0], $base);
    if ($abs === FALSE) {
      continue;
    }
    $r = provision_static_rule($abs, $seed[0], $job['rules']);
    if ($r[0] === FALSE) {
      provision_static_append($state, 'refused.tsv', $r[1] . "\t" . $seed[0] . "\t" . $seed[1]);
      continue;
    }
    if ($seed[1] !== 'well-known') {
      provision_static_append($state, 'starts.tsv', $r[0] . "\t" . $seed[1]);
    }
    if (isset($seen[$r[0]])) {
      continue;
    }
    $seen[$r[0]] = 1;
    $queue[] = $r[0] . "\t" . $r[1] . "\t" . $seed[1] . "\t" . $seed[1];
  }
  file_put_contents($state . '/seen.txt', implode("\n", array_keys($seen)) . (count($seen) ? "\n" : ''));
  file_put_contents($state . '/queue.0.txt', implode("\n", $queue) . (count($queue) ? "\n" : ''));
  $run = provision_static_run_read($state);
  $run['first_started'] = date('c');
  provision_static_run_write($state, $run);
}

/**
 * Run the fetch loop.
 *
 * @param array $job
 *   'next' (the staging folder), 'state' (the state folder), 'host',
 *   'scheme', 'connect', 'auth' (see provision_static_curl_head()),
 *   'bounds' (provision_static_bounds()), 'seeds' (array of array(address,
 *   kind): read only when the run starts over) and 'fresh' (TRUE to start
 *   over even when a run is to be continued).
 *
 * @return array
 *   'end': complete, or incomplete:<bound> (depth, items, time, bytes,
 *   killed); 'rounds', 'requests' and 'seconds' of this run; 'continued':
 *   whether it went on from an earlier run.
 */
function provision_static_fetch($job) {
  $state = $job['state'];
  $job['rules'] = array(
    'host' => strtolower($job['host']),
    'scheme' => $job['scheme'],
    'max_len' => (int) $job['bounds']['max_len'],
    'max_seg' => (int) $job['bounds']['max_seg'],
    'max_repeat' => (int) $job['bounds']['max_repeat'],
  );
  $continued = !$job['fresh'] && is_file($state . '/run.ini') && is_dir($job['next']);
  if (!$continued) {
    provision_static_fetch_seed($job, $state);
  }
  // The copy's files are readable by the web server and writable by the
  // account's system user only, whatever the umask of the task.
  $umask = umask(022);
  $t0 = time();
  $deadline = $t0 + (int) $job['bounds']['max_seconds'];
  $run = provision_static_run_read($state);
  $run['runs'] = (int) $run['runs'] + 1;
  provision_static_run_write($state, $run);
  $tally = provision_static_tally_read($state);
  // The other counters add up over the runs of one copy; a bound says what
  // stopped this run, so an earlier run's does not carry over.
  foreach (array_keys($tally) as $key) {
    if (strpos($key, 'bound:') === 0) {
      unset($tally[$key]);
    }
  }
  $seen = array();
  foreach (provision_static_lines($state, 'seen.txt') as $key) {
    $seen[$key] = 1;
  }
  // Addresses a lower bound left out are taken again while there is room.
  $overflow = provision_static_lines($state, 'overflow.txt');
  if ($overflow && count($seen) < $job['bounds']['max_items']) {
    $back = array();
    $rest = array();
    foreach ($overflow as $line) {
      $key = strtok($line, "\t");
      if (isset($seen[$key])) {
        continue;
      }
      if (count($seen) < $job['bounds']['max_items']) {
        $seen[$key] = 1;
        provision_static_append($state, 'seen.txt', $key);
        $back[] = $line;
      }
      else {
        $rest[] = $line;
      }
    }
    if ($back) {
      file_put_contents($state . '/queue.' . $run['round'] . '.txt', implode("\n", $back) . "\n", FILE_APPEND);
    }
    file_put_contents($state . '/overflow.txt', $rest ? implode("\n", $rest) . "\n" : '');
  }
  $requests = 0;
  $rounds = 0;
  $end = '';
  while ($end === '') {
    $r = (int) $run['round'];
    $queue = provision_static_lines($state, 'queue.' . $r . '.txt');
    $pos = (int) $run['pos'];
    if ($pos >= count($queue)) {
      if (count($queue) === 0) {
        $end = 'complete';
        continue;
      }
      // The round is done: the next one, or the end.
      $run['round'] = $r + 1;
      $run['pos'] = 0;
      provision_static_run_write($state, $run);
      $rounds++;
      if (!provision_static_lines($state, 'queue.' . ($r + 1) . '.txt')) {
        $end = 'complete';
      }
      continue;
    }
    if ($r >= $job['bounds']['depth']) {
      $end = 'incomplete:depth';
      continue;
    }
    if (time() >= $deadline) {
      $end = 'incomplete:time';
      continue;
    }
    if (!provision_static_load_wait($job['bounds'], $deadline, $state)) {
      $end = 'incomplete:time';
      continue;
    }
    if (!provision_static_space_ok($job['next'], $job['bounds'])) {
      $end = 'incomplete:bytes';
      continue;
    }
    // One part of the round: one curl process.
    $part = array_slice($queue, $pos, (int) $job['bounds']['chunk'], TRUE);
    $raw = $state . '/raw';
    provision_static_rmtree($raw);
    @mkdir($raw, 0700, TRUE);
    $cfg = provision_static_curl_head($job);
    $free = @disk_free_space($job['next']);
    if ($free !== FALSE) {
      $room = $free - provision_static_margin($job['next'], $job['bounds']);
      $cfg[] = 'max-filesize = ' . sprintf('%.0f', max(1048576, min($room, 4294967296)));
    }
    $base_url = $job['scheme'] . '://' . $job['host'];
    foreach ($part as $i => $line) {
      $f = explode("\t", $line);
      $cfg[] = 'url = ' . provision_static_curl_quote($base_url . $f[1]);
      $cfg[] = 'output = ' . provision_static_curl_quote($raw . '/' . $i);
    }
    $cfg_file = $state . '/curl.cfg';
    file_put_contents($cfg_file, implode("\n", $cfg) . "\n");
    @chmod($cfg_file, 0600);
    $rs = microtime(TRUE);
    $rc = provision_static_curl_exec($cfg_file, $state . '/curl.log', $state . '/curl.err');
    @unlink($cfg_file);
    if ($rc >= 128) {
      // Killed: the part is discarded, the next run asks it again.
      provision_static_rmtree($raw);
      provision_static_append($state, 'rounds.log', 'round ' . $r . ' part at ' . $pos . ' killed (curl exit ' . $rc . ') at ' . date('c'));
      $end = 'incomplete:killed';
      continue;
    }
    $new = provision_static_digest($job, $state, $queue, $state . '/curl.log', $seen, $tally);
    if ($new) {
      file_put_contents($state . '/queue.' . ($r + 1) . '.txt', implode("\n", $new) . "\n", FILE_APPEND);
    }
    provision_static_rmtree($raw);
    $requests += count($part);
    $run['pos'] = $pos + count($part);
    $run['requests'] = (int) $run['requests'] + count($part);
    provision_static_run_write($state, $run);
    provision_static_tally_write($state, $tally);
    provision_static_append($state, 'rounds.log', sprintf('round %d part %d-%d curl_rc=%d seconds=%.1f next=%d',
      $r, $pos, $pos + count($part), $rc, microtime(TRUE) - $rs, count($new)));
    drush_log(dt('Static copy: round @round, @done of @all addresses asked.', array(
      '@round' => $r + 1,
      '@done' => $pos + count($part),
      '@all' => count($queue),
    )), 'info');
  }
  if ($end === 'complete' && !empty($tally['bound:max-items']) && provision_static_lines($state, 'overflow.txt')) {
    $end = 'incomplete:items';
  }
  provision_static_tally_write($state, $tally);
  umask($umask);
  return array(
    'end' => $end,
    'rounds' => $rounds,
    'requests' => $requests,
    'seconds' => time() - $t0,
    'continued' => $continued,
  );
}
