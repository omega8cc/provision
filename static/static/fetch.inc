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
 * The site is not trusted (see reader.inc). Every line of a run file is
 * written by provision_static_row(), which removes the control characters of
 * each field; an answer is matched to its request by the task's own counter,
 * never by a path its answer line carries; a queue line is checked against
 * the rules again when it is read; and a stored file's folder is proven to
 * lie inside the staging folder before the file is moved there.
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
 * Where the curl the fetch runs is looked for, in order: the one BOA builds,
 * then the system's.
 */
define('PROVISION_STATIC_CURL_PATHS', '/usr/local/bin/curl /usr/bin/curl');

/**
 * The oldest curl the fetch runs with: from 8.4.0 on, max-filesize also
 * stops an answer whose size its header lines do not give.
 */
define('PROVISION_STATIC_CURL_MIN', '8.4.0');

/**
 * The seconds one request may take: an answer cut at this time is failed,
 * never stored. A part of a round holds no more requests than its time left
 * divided by this.
 */
define('PROVISION_STATIC_ASK_SECONDS', 120);

/**
 * The folders and files one answer may make in the staging folder: an
 * address of at most PROVISION_STATIC_MAX_DEPTH segments is that many
 * folders and one file.
 */
define('PROVISION_STATIC_ANSWER_INODES', 41);

/**
 * The largest answer read for a live ask of a page (the front page, the
 * check's sample) and for one of a site's small files (its not-found page,
 * an alias's robots and llms files).
 */
define('PROVISION_STATIC_ASK_PAGE', 8388608);
define('PROVISION_STATIC_ASK_SMALL', 1048576);

/**
 * The largest value a bound takes: any bound times its unit (a MB, an hour)
 * then stays a number curl and PHP's integers read.
 */
define('PROVISION_STATIC_BOUND_MAX', 1000000000);

/**
 * The curl every call of the engine runs: the first of
 * PROVISION_STATIC_CURL_PATHS that is an executable file, found once.
 */
function provision_static_curl() {
  static $curl = NULL;
  if (is_null($curl)) {
    $curl = '';
    foreach (explode(' ', PROVISION_STATIC_CURL_PATHS) as $path) {
      if ($path !== '' && is_file($path) && is_executable($path)) {
        $curl = $path;
        break;
      }
    }
  }
  return $curl;
}

/**
 * The version of the curl the fetch runs, or ''.
 */
function provision_static_curl_version() {
  if (provision_static_curl() === '') {
    return '';
  }
  $out = array();
  $rc = 0;
  exec(escapeshellarg(provision_static_curl()) . ' -q --version 2>/dev/null', $out, $rc);
  if ($rc === 0 && isset($out[0]) && preg_match('/^curl ([0-9]+\.[0-9]+\.[0-9]+)/', $out[0], $m)) {
    return $m[1];
  }
  return '';
}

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
    // The largest file kept, in MB: a larger one is left out and named in
    // the report. Above the largest upload BOA's web server takes (395 MB),
    // so every file uploaded through the site fits.
    'max_file_mb' => 400,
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
 * --static-<bound> options. A value that is not a positive number of at
 * most PROVISION_STATIC_BOUND_MAX is passed over: a bad line never disables
 * a bound. A bound counted in whole units takes the whole part of a value,
 * and passes over one under 1, which would be cut to 0 where it is used.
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
  // The bounds that take a fraction; every other counts whole units.
  $fraction = array('margin_mb' => TRUE, 'max_file_mb' => TRUE, 'load_per_cpu' => TRUE);
  foreach ($layers as $layer) {
    foreach (array_keys($bounds) as $key) {
      if (isset($layer[$key]) && !is_array($layer[$key]) && is_numeric($layer[$key]) && $layer[$key] > 0 && $layer[$key] <= PROVISION_STATIC_BOUND_MAX) {
        $value = $layer[$key] + 0;
        if (!isset($fraction[$key])) {
          $value = (int) floor($value);
          if ($value < 1) {
            continue;
          }
        }
        $bounds[$key] = $value;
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
      provision_static_row($state, 'rounds.log', array('pause load=' . $load . ' at ' . date('c')));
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
 * The room on the account's disk above its margins: bytes (the margin of
 * provision_static_margin()) and inodes (the margin every copying task of
 * Provision keeps). -1 for a measure that could not be read.
 */
function provision_static_room($path, $bounds) {
  $free = @disk_free_space($path);
  $bytes = ($free === FALSE) ? -1.0 : max(0.0, $free - provision_static_margin($path, $bounds));
  $inodes = -1.0;
  if (function_exists('provision_path_inodes') && function_exists('provision_inode_margin')) {
    $in = provision_path_inodes($path);
    if (is_array($in)) {
      $inodes = max(0.0, $in['free'] - provision_inode_margin($in['total']));
    }
  }
  return array('bytes' => $bytes, 'inodes' => $inodes);
}

/**
 * The size of the next part of a round, and the largest answer it takes.
 *
 * A part holds no more answers than the chunk bound, than the byte room
 * holds of its largest answer, than the inode room holds of what one answer
 * makes, and than its time left holds of the longest request; at least one
 * while there is room and time.
 *
 * @param array $room
 *   provision_static_room().
 * @param int $time_left
 *   Seconds to the run's deadline.
 *
 * @return array
 *   'n' (0 when nothing fits), 'why' (bytes, inodes or time when n is 0),
 *   'max_file' (bytes: the bound, or less when the room is less) and
 *   'bound' (whether max_file is the bound itself) and 'max_time' (the
 *   seconds each request may take).
 */
function provision_static_part_size($bounds, $room, $time_left) {
  $bound = provision_static_max_file($bounds);
  $part = array('n' => 0, 'why' => '', 'max_file' => $bound, 'bound' => TRUE, 'max_time' => PROVISION_STATIC_ASK_SECONDS);
  $n = (float) max(1, (int) $bounds['chunk']);
  if ($room['bytes'] >= 0) {
    if ($room['bytes'] < 1) {
      $part['why'] = 'bytes';
      return $part;
    }
    if ($room['bytes'] < $bound) {
      $part['max_file'] = floor($room['bytes']);
      $part['bound'] = FALSE;
    }
    $n = min($n, max(1, floor($room['bytes'] / $part['max_file'])));
  }
  if ($room['inodes'] >= 0) {
    $fit = floor($room['inodes'] / PROVISION_STATIC_ANSWER_INODES);
    if ($fit < 1) {
      $part['why'] = 'inodes';
      return $part;
    }
    $n = min($n, $fit);
  }
  if ($time_left <= 0) {
    $part['why'] = 'time';
    return $part;
  }
  $n = min($n, max(1, floor($time_left / PROVISION_STATIC_ASK_SECONDS)));
  $part['n'] = (int) $n;
  $part['max_time'] = provision_static_max_time($time_left, $n);
  return $part;
}

/**
 * The largest answer kept under the file bound, in whole bytes, at least
 * one: curl reads a size limit of 0 as none.
 */
function provision_static_max_file($bounds) {
  return max(1.0, floor((float) $bounds['max_file_mb'] * 1048576));
}

/**
 * The time each of $n requests may take, in whole seconds: the longest
 * request, or less when the time left holds less, and at least one.
 */
function provision_static_max_time($time_left, $n) {
  return (int) max(1, min(PROVISION_STATIC_ASK_SECONDS, floor($time_left / max(1, $n))));
}

/**
 * One field of a run file: no tab, line end, NUL or other control character
 * (they would move a column or add a line), at most $max bytes.
 */
function provision_static_field($value, $max = 2048) {
  return substr(preg_replace('/[\x00-\x1F\x7F]/', '', (string) $value), 0, $max);
}

/**
 * The one line a row of fields makes in a run file.
 */
function provision_static_row_line($fields) {
  $clean = array();
  foreach (array_values((array) $fields) as $field) {
    $clean[] = provision_static_field($field);
  }
  return implode("\t", $clean) . "\n";
}

/**
 * Append one row to a state file. Every line of every run file is written
 * here or by provision_static_rows_put(), never built by hand.
 */
function provision_static_row($state, $name, $fields) {
  file_put_contents($state . '/' . $name, provision_static_row_line($fields), FILE_APPEND);
}

/**
 * Write rows to a state file, appended or in place of what it held.
 */
function provision_static_rows_put($state, $name, $rows, $append) {
  $body = '';
  foreach ($rows as $fields) {
    $body .= provision_static_row_line($fields);
  }
  file_put_contents($state . '/' . $name, $body, $append ? FILE_APPEND : 0);
}

/**
 * Mark queue rows' keys as seen, once the rows are in a queue: a run killed
 * in between asks them again rather than losing them.
 */
function provision_static_seen_put($state, $rows) {
  $keys = array();
  foreach ($rows as $fields) {
    $keys[] = array($fields[0]);
  }
  provision_static_rows_put($state, 'seen.txt', $keys, TRUE);
}

/**
 * The most lines any read of a run file takes when the caller gives no cap:
 * the default items bound.
 */
define('PROVISION_STATIC_ROWS_READ', 200000);

/**
 * The lines of a state file, empty lines dropped: at most $max lines are
 * read, from the start, and nothing past them.
 */
function provision_static_lines($state, $name, $max = 0) {
  $file = $state . '/' . $name;
  $lines = array();
  if (!is_file($file) || is_link($file)) {
    return $lines;
  }
  $max = ($max > 0) ? (int) $max : PROVISION_STATIC_ROWS_READ;
  $h = @fopen($file, 'rb');
  if ($h === FALSE) {
    return $lines;
  }
  $n = 0;
  while ($n < $max && ($line = fgets($h)) !== FALSE) {
    $n++;
    $line = rtrim($line, "\n");
    if ($line !== '') {
      $lines[] = $line;
    }
  }
  fclose($h);
  return $lines;
}

/**
 * Whether a state file holds anything.
 */
function provision_static_has_rows($state, $name) {
  $file = $state . '/' . $name;
  return is_file($file) && !is_link($file) && @filesize($file) > 0;
}

/**
 * The most rows one run file holds: the items bound. A run file the site
 * decides the length of (refused.tsv, overflow.txt, starts.tsv, forms.tsv,
 * ajax.txt, too-large.tsv) stops there; every other one is bounded by the
 * items bound by its making.
 */
function provision_static_rows_cap($bounds) {
  return max(1, (int) $bounds['max_items']);
}

/**
 * Start the row caps of a run: the rows each capped file already holds,
 * counted up to the cap, and no row written yet in this run.
 */
function provision_static_rows_begin($state, $bounds) {
  $GLOBALS['provision_static_rows'] = array('state' => $state, 'cap' => provision_static_rows_cap($bounds), 'count' => array(), 'once' => array());
  foreach (array('refused.tsv', 'overflow.txt', 'starts.tsv', 'forms.tsv', 'ajax.txt', 'too-large.tsv') as $name) {
    $GLOBALS['provision_static_rows']['count'][$name] = count(provision_static_lines($state, $name, $GLOBALS['provision_static_rows']['cap']));
  }
}

/**
 * Append a row to a run file the site decides the length of: while the file
 * holds fewer rows than the cap, and once per $once value in this run when
 * one is given. A row left out at the cap is counted in the tally
 * (rows-cut:<file>), never written.
 *
 * @return bool
 *   Whether the row was written.
 */
function provision_static_row_capped($state, $name, $fields, &$tally, $once = NULL) {
  $rows = &$GLOBALS['provision_static_rows'];
  if (!is_array($rows) || $rows['state'] !== $state) {
    provision_static_rows_begin($state, array('max_items' => PROVISION_STATIC_ROWS_READ));
  }
  if (!is_null($once)) {
    $mark = substr(md5($name . "\0" . $once, TRUE), 0, 8);
    if (isset($rows['once'][$mark])) {
      return FALSE;
    }
  }
  $have = isset($rows['count'][$name]) ? $rows['count'][$name] : 0;
  if ($have >= $rows['cap']) {
    provision_static_tally($tally, 'rows-cut:' . $name);
    return FALSE;
  }
  if (!is_null($once)) {
    $rows['once'][$mark] = 1;
  }
  $rows['count'][$name] = $have + 1;
  provision_static_row($state, $name, $fields);
  return TRUE;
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
    $body .= provision_static_row_line(array($key, (int) $value));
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
function provision_static_curl_head($door, $max_time = PROVISION_STATIC_ASK_SECONDS) {
  $cfg = array();
  $cfg[] = 'globoff';
  $cfg[] = 'silent';
  $cfg[] = 'show-error';
  $cfg[] = 'max-time = ' . max(1, min(PROVISION_STATIC_ASK_SECONDS, (int) $max_time));
  $cfg[] = 'connect-timeout = 10';
  $cfg[] = 'proto = "=http,https"';
  // No proxy from the environment takes a request off loopback.
  $cfg[] = 'noproxy = "*"';
  $cfg[] = 'user-agent = ' . provision_static_curl_quote(PROVISION_STATIC_AGENT);
  $cfg[] = 'connect-to = ' . provision_static_curl_quote($door['connect']);
  if ($door['scheme'] === 'https') {
    // The certificate is the box's own, asked on loopback.
    $cfg[] = 'insecure';
  }
  if ($door['auth'] !== '') {
    $cfg[] = 'user = ' . provision_static_curl_quote($door['auth']);
  }
  // The columns curl owns first (the transfer's own exit code says whether
  // the answer came whole), then the answer's file (the task's own name),
  // then the two the site chooses, its redirect target and its content
  // type. provision_static_answers() reads them back.
  $cfg[] = 'write-out = "%{http_code}\t%{exitcode}\t%{size_download}\t%{time_total}\t%{filename_effective}\t%{redirect_url}\t%{content_type}\n"';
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
  // -q first: curl reads no config file of its own from the home folder
  // (.curlrc, .config/curlrc), which the account's shell login may be able
  // to write; the task's own file is the only one.
  $cmd = $prefix . escapeshellarg(provision_static_curl()) . ' -q -K ' . escapeshellarg($cfg_file) . ' > ' . escapeshellarg($log_file) . ' 2> ' . escapeshellarg($err_file);
  $out = array();
  $rc = 0;
  exec($cmd, $out, $rc);
  return (int) $rc;
}

/**
 * Ask a list of addresses once, outside the rounds: the check's sample, the
 * aliases' front pages and files, the not-found page.
 *
 * The addresses are asked in groups, one curl process each. A group holds
 * no more addresses than the time left to the deadline holds of the longest
 * request (at least one while there is time), and than the room on the disk
 * above the margin holds of the largest answer. An address there was no time
 * or room for is not asked and has no row.
 *
 * @param array $door
 *   As provision_static_curl_head() takes it.
 * @param array $addresses
 *   Addresses (path and query) to ask.
 * @param string $dir
 *   A private scratch folder for the answers.
 * @param array $limits
 *   'max_file': the largest answer read, in bytes (a larger one is cut, its
 *   exit code 63); 'deadline': a Unix time; 'margin': the bytes kept free on
 *   the disk.
 * @param array $asked
 *   Set to the indices asked, as keys.
 *
 * @return array
 *   One row per address that answered, as provision_static_answers() gives
 *   it, keyed by its index in $addresses. The body file is always
 *   $dir/<index>, the task's own name.
 */
function provision_static_ask($door, $addresses, $dir, $limits, &$asked = NULL) {
  $asked = array();
  if (!provision_static_mkdir($dir, 0700)) {
    return array();
  }
  $limits = (array) $limits + array(
    'max_file' => PROVISION_STATIC_ASK_SMALL,
    'deadline' => time() + PROVISION_STATIC_ASK_SECONDS,
    'margin' => 1073741824.0,
  );
  $base = $door['scheme'] . '://' . $door['host'];
  $addresses = array_values($addresses);
  $all = count($addresses);
  $rows = array();
  $pos = 0;
  while ($pos < $all) {
    $left = (int) $limits['deadline'] - time();
    if ($left <= 0) {
      break;
    }
    $n = min($all - $pos, max(1, (int) floor($left / PROVISION_STATIC_ASK_SECONDS)));
    $free = @disk_free_space($dir);
    if ($free !== FALSE) {
      $fit = floor(($free - (float) $limits['margin']) / max(1.0, (float) $limits['max_file']));
      if ($fit < 1) {
        break;
      }
      $n = (int) min($n, $fit);
    }
    $cfg = provision_static_curl_head($door, provision_static_max_time($left, $n));
    $cfg[] = 'max-filesize = ' . sprintf('%.0f', max(1.0, floor((float) $limits['max_file'])));
    $group = array();
    for ($i = $pos; $i < $pos + $n; $i++) {
      $cfg[] = 'url = ' . provision_static_curl_quote($base . $addresses[$i]);
      $cfg[] = 'output = ' . provision_static_curl_quote($dir . '/' . $i);
      $group[$i] = 1;
      $asked[$i] = 1;
    }
    $cfg_file = $dir . '/ask.cfg';
    file_put_contents($cfg_file, implode("\n", $cfg) . "\n");
    @chmod($cfg_file, 0600);
    provision_static_curl_exec($cfg_file, $dir . '/ask.log', $dir . '/ask.err');
    @unlink($cfg_file);
    $dropped = 0;
    $rows += provision_static_answers($dir . '/ask.log', $dir, $group, $dropped);
    $pos += $n;
  }
  return $rows;
}

/**
 * The answers of one curl process, each matched to its request by the
 * task's own counter.
 *
 * An answer line is the write-out of provision_static_curl_head(). The file
 * column must be exactly $dir/<n> for an index n that was asked and has no
 * answer yet; the body file is then that name, worked out here. A line that
 * fails any of it is dropped and counted in $dropped. The site's two columns
 * come last: a tab in its redirect target or content type stays inside them,
 * and the content type is cut to a plain media type, or to nothing. An
 * answer whose transfer did not end well (a time or size limit cut it off)
 * is a failed one, code 0, whatever status line came before the cut; one
 * cut at the size limit (exit code 63) keeps its status and media type.
 *
 * @param string $log_file
 *   curl's output.
 * @param string $dir
 *   The folder the answers were written to.
 * @param array $asked
 *   The indices asked, as keys.
 * @param int $dropped
 *   Counts the lines dropped.
 *
 * @return array
 *   index => array(code, media type, body file, redirect target, size,
 *   curl's exit code for the transfer).
 */
function provision_static_answers($log_file, $dir, $asked, &$dropped) {
  $rows = array();
  $lines = is_file($log_file) ? file($log_file, FILE_IGNORE_NEW_LINES) : array();
  $prefix = $dir . '/';
  foreach ((array) $lines as $line) {
    $c = explode("\t", $line, 7);
    if (count($c) !== 7
      || !preg_match('/^[0-9]{3}$/D', $c[0])
      || !preg_match('/^[0-9]{1,3}$/D', $c[1])
      || !preg_match('/^[0-9]{1,15}$/D', $c[2])
      || strpos($c[4], $prefix) !== 0
      || !preg_match('/^(?:0|[1-9][0-9]{0,8})$/D', substr($c[4], strlen($prefix)))) {
      $dropped++;
      continue;
    }
    $i = (int) substr($c[4], strlen($prefix));
    if (!isset($asked[$i]) || isset($rows[$i])) {
      $dropped++;
      continue;
    }
    $exit = (int) $c[1];
    if ($exit === 63) {
      // Cut at the size limit: the status and the content type came whole,
      // the body did not.
      $rows[$i] = array((int) $c[0], provision_static_media_type($c[6]), $prefix . $i, '', (int) $c[2], 63);
      continue;
    }
    if ($exit !== 0) {
      $rows[$i] = array(0, '', $prefix . $i, '', (int) $c[2], $exit);
      continue;
    }
    $rows[$i] = array((int) $c[0], provision_static_media_type($c[6]), $prefix . $i, (string) $c[5], (int) $c[2], 0);
  }
  return $rows;
}

/**
 * A content type cut to its plain media type (type/subtype, lower case), or
 * '' for anything else.
 */
function provision_static_media_type($ctype) {
  $t = strtolower(trim((string) strtok((string) $ctype, ';')));
  return preg_match('#^[a-z0-9][a-z0-9!\#$&^_.+-]{0,63}/[a-z0-9][a-z0-9!\#$&^_.+-]{0,126}$#D', $t) ? $t : '';
}

/**
 * Whether a folder's real path is the staging folder's real path or lies
 * under it.
 */
function provision_static_inside($dir, $root) {
  $rd = realpath($dir);
  $rr = realpath($root);
  if ($rd === FALSE || $rr === FALSE) {
    return FALSE;
  }
  return strpos($rd . '/', rtrim($rr, '/') . '/') === 0;
}

/**
 * The fields of a queue line, checked again as it is read: four fields, a
 * kind the engine writes, a request that starts with / and that the rules,
 * asked of the site's own address plus the request, give back with the same
 * key. FALSE for any other line, whatever wrote it.
 */
function provision_static_queue_fields($line, $job) {
  $f = explode("\t", (string) $line);
  if (count($f) !== 4 || $f[1] === '' || $f[1][0] !== '/' || !provision_static_kind_ok($f[3])) {
    return FALSE;
  }
  $r = provision_static_rule($job['scheme'] . '://' . $job['host'] . $f[1], $f[1], $job['rules']);
  if ($r[0] === FALSE || $r[0] !== $f[0] || $r[1] !== $f[1]) {
    return FALSE;
  }
  return $f;
}

/**
 * A content type reduced to what a copy can keep: the media type, with the
 * XML, JSON and JavaScript families each read as one. Drupal sends a script
 * it has just built as text/javascript, and nginx the same file, from then
 * on, as application/javascript.
 */
function provision_static_ctype_family($ctype) {
  $t = strtolower(trim((string) strtok((string) $ctype, ';')));
  if (strpos($t, 'xml') !== FALSE) {
    return 'xml';
  }
  if (strpos($t, 'json') !== FALSE) {
    return 'json';
  }
  if (preg_match('~^(?:text|application)/(?:x-)?(?:java|ecma)script$~D', $t)) {
    return 'javascript';
  }
  return $t;
}

/**
 * The title of an HTML file, or ''.
 */
function provision_static_title_of($file) {
  $head = @file_get_contents($file, FALSE, NULL, 0, 262144);
  if (!is_string($head)) {
    return '';
  }
  // Found by position, not by a pattern: a page of unclosed title tags
  // costs no more than its length. No control character is kept.
  $a = stripos($head, '<title');
  $b = ($a === FALSE) ? FALSE : strpos($head, '>', $a);
  $c = ($b === FALSE) ? FALSE : stripos($head, '</title>', $b);
  if ($c === FALSE) {
    return '';
  }
  $t = html_entity_decode(strip_tags(substr($head, $b + 1, $c - $b - 1)), ENT_QUOTES, 'UTF-8');
  $t = preg_replace('/[\x00-\x1F\x7F]/', ' ', $t);
  return trim((string) preg_replace('/\s+/u', ' ', $t));
}

/**
 * Make one folder, never its parents: the parent must be a folder already,
 * and no link. The mode is set, whatever the umask. A task whose copy folder
 * is gone stops there and never makes it again.
 */
function provision_static_mkdir($path, $mode) {
  $parent = dirname($path);
  if (!is_dir($parent) || is_link($parent)) {
    return FALSE;
  }
  if (!is_dir($path) && !is_link($path) && !@mkdir($path, $mode)) {
    return FALSE;
  }
  if (!is_dir($path) || is_link($path)) {
    return FALSE;
  }
  return @chmod($path, $mode);
}

/**
 * Text the site chose, as the task keeps it: no control character, at most
 * $max characters (bytes when it is not UTF-8).
 */
function provision_static_text_cut($value, $max) {
  $v = preg_replace('/[\x00-\x1F\x7F]/', '', (string) $value);
  if (strlen($v) <= $max) {
    return $v;
  }
  if (preg_match('/^.{0,' . (int) $max . '}/su', $v, $m)) {
    return $m[0];
  }
  return substr($v, 0, $max);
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
 * @param array $q
 *   The queue line's fields (provision_static_queue_fields()).
 * @param string $ctype
 *   The answer's media type (provision_static_media_type()).
 * @param string $fname
 *   The answer's body file, the task's own name.
 *
 * @return string
 *   The stored name, or '' when the answer was not stored (the reason is
 *   in the state files).
 */
function provision_static_store($job, $state, $q, $code, $ctype, $size, $redir, $fname, &$tally) {
  $key = $q[0];
  $req = $q[1];
  $from = $q[2];
  if ($code >= 300 && $code < 400) {
    provision_static_row($state, 'redirects.tsv', array($key, $code, $redir, $from));
    return '';
  }
  if ($code != 200) {
    provision_static_row($state, 'failed.tsv', array($key, $code, $from));
    return '';
  }
  $name = provision_static_store_name($key, $ctype);
  if ($name === FALSE) {
    provision_static_row($state, 'refused.tsv', array('no-store-type:' . $ctype, $req, $from));
    return '';
  }
  // The name is proven before anything is made: no folder step, no empty
  // segment, nothing absolute. The nearest folder on its way that exists is
  // proven inside the staging folder before any folder is made under it,
  // and the folder's real path once it is made, so no link on the way
  // leads outside.
  if (!provision_static_name_safe($name)) {
    provision_static_row($state, 'refused.tsv', array('unsafe-name', $req, $from));
    return '';
  }
  // Drush loads a file of that name as a command file, from more places
  // than its own folders.
  if (provision_static_drush_name($name)) {
    provision_static_row($state, 'refused.tsv', array('drush-file', $req, $from));
    return '';
  }
  $dest = $job['next'] . '/' . $name;
  $dir = dirname($dest);
  $have = $dir;
  while (!file_exists($have) && !is_link($have) && $have !== dirname($have)) {
    $have = dirname($have);
  }
  if (!provision_static_inside($have, $job['next'])) {
    provision_static_row($state, 'refused.tsv', array('unsafe-name', $req, $from));
    return '';
  }
  if (!is_dir($dir)) {
    @mkdir($dir, 0755, TRUE);
  }
  if (!is_dir($dir) || is_link($dir)) {
    provision_static_row($state, 'refused.tsv', array('name-taken', $req, $name));
    return '';
  }
  if (!provision_static_inside($dir, $job['next'])) {
    provision_static_row($state, 'refused.tsv', array('unsafe-name', $req, $from));
    return '';
  }
  if (file_exists($dest) || is_link($dest)) {
    // Another address of the same page (with and without its trailing
    // slash): the copy serves both from the one file.
    provision_static_tally($tally, 'same-name');
    return '';
  }
  if (!is_file($fname) || is_link($fname) || !@rename($fname, $dest)) {
    provision_static_row($state, 'refused.tsv', array('name-taken', $req, $name));
    return '';
  }
  provision_static_row($state, 'stored.tsv', array($key, $req, $code, $ctype, (int) $size, $name, $q[3]));
  provision_static_tally($tally, 'stored');
  provision_static_tally($tally, 'bytes', (int) $size);
  return $name;
}

/**
 * The name a link's kind is counted under in the tally: one of a closed set,
 * so no page adds a counter of its own. An element a page names files with
 * keeps its name; any other element is counted as "element".
 */
function provision_static_kind_count($kind) {
  $kind = preg_replace('/:.*$/s', '', (string) $kind);
  $at = strpos($kind, '@');
  if ($at === FALSE) {
    $plain = array('front', 'node', 'well-known', 'sitemap', 'redirect', 'pager-expand', 'css-url', 'css-import', 'style-attr', 'style-el');
    return in_array($kind, $plain, TRUE) ? $kind : 'other';
  }
  $tag = substr($kind, 0, $at);
  $tags = array('a', 'link', 'area', 'img', 'image', 'script', 'source', 'iframe', 'frame', 'video', 'audio', 'embed', 'track', 'input', 'object', 'lazy');
  if (!in_array($tag, $tags, TRUE)) {
    $tag = 'element';
  }
  $attr = substr($kind, $at + 1);
  return $tag . '@' . (preg_match('/^[a-z-]{1,24}$/D', $attr) ? $attr : 'other');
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
      // Once per rule and link in a run, with the first page that held it.
      provision_static_row_capped($state, 'refused.tsv', array($r[1], $raw, $req), $tally, $r[1] . "\t" . $raw);
    }
    return;
  }
  if (!provision_static_kind_ok($kind)) {
    $kind = 'other';
  }
  if ($kind === 'sitemap') {
    provision_static_row_capped($state, 'starts.tsv', array($r[0], 'sitemap'), $tally, $r[0]);
  }
  if (isset($seen[$r[0]])) {
    return;
  }
  if (count($seen) >= $job['bounds']['max_items']) {
    provision_static_tally($tally, 'bound:max-items');
    provision_static_row_capped($state, 'overflow.txt', array($r[0], $r[1], $req, $kind), $tally, $r[0]);
    return;
  }
  $seen[$r[0]] = 1;
  provision_static_tally($tally, 'found-by:' . provision_static_kind_count($kind));
  $next[] = array($r[0], $r[1], $req, $kind);
  if (preg_match('/^([^?]*)\?page=(\d+)$/D', $r[0], $pm)) {
    $pmax[$pm[1]] = max(isset($pmax[$pm[1]]) ? $pmax[$pm[1]] : 0, (int) $pm[2]);
  }
}

/**
 * The links of a stored answer, read within the fixed limits.
 *
 * A page or style sheet larger than PROVISION_STATIC_PAGE_MAX is kept but
 * not read; a sitemap or robots file is read up to PROVISION_STATIC_SITEMAP_MAX.
 * Each limit reached is counted in the tally (limit:<name>), which the report
 * names.
 *
 * @return array
 *   'links', 'base', 'forms', 'ajax', as provision_static_html_links() gives
 *   them.
 */
function provision_static_answer_links($file, $ctype, $page, &$tally) {
  $out = array('links' => array(), 'base' => $page, 'forms' => array(), 'ajax' => FALSE);
  $size = @filesize($file);
  $size = ($size === FALSE) ? 0 : (float) $size;
  $html = stripos($ctype, 'text/html') === 0;
  if ($html || stripos($ctype, 'text/css') === 0) {
    if ($size > PROVISION_STATIC_PAGE_MAX) {
      provision_static_tally($tally, 'limit:page-too-big');
      return $out;
    }
    $body = (string) @file_get_contents($file, FALSE, NULL, 0, PROVISION_STATIC_PAGE_MAX);
    if ($html) {
      $read = provision_static_html_links($body, $page);
      if ($read['attrs']) {
        provision_static_tally($tally, 'limit:attrs-per-element');
        return $out;
      }
      if ($read['srcset']) {
        provision_static_tally($tally, 'limit:srcset-candidates');
      }
      $out['base'] = $read['base'];
      $out['forms'] = $read['forms'];
      if (count($out['forms']) > PROVISION_STATIC_LINKS_MAX) {
        provision_static_tally($tally, 'limit:forms-per-page');
        $out['forms'] = array_slice($out['forms'], 0, PROVISION_STATIC_LINKS_MAX);
      }
      $out['ajax'] = $read['ajax'];
      $links = $read['links'];
    }
    else {
      $links = provision_static_css_links($body, PROVISION_STATIC_LINKS_MAX);
    }
    if (count($links) > PROVISION_STATIC_LINKS_MAX) {
      provision_static_tally($tally, 'limit:links-per-page');
      $links = array_slice($links, 0, PROVISION_STATIC_LINKS_MAX);
    }
    $out['links'] = $links;
    return $out;
  }
  if (stripos($ctype, 'xml') !== FALSE || stripos($ctype, 'text/plain') === 0) {
    if ($size > PROVISION_STATIC_SITEMAP_MAX) {
      provision_static_tally($tally, 'limit:sitemap-size');
    }
    $links = provision_static_sitemap_links((string) @file_get_contents($file, FALSE, NULL, 0, PROVISION_STATIC_SITEMAP_MAX), $ctype, PROVISION_STATIC_SITEMAP_LINKS);
    if (count($links) > PROVISION_STATIC_SITEMAP_LINKS) {
      provision_static_tally($tally, 'limit:sitemap-links');
      $links = array_slice($links, 0, PROVISION_STATIC_SITEMAP_LINKS);
    }
    $out['links'] = $links;
  }
  return $out;
}

/**
 * Read the answers of one part of a round: store them, take their links.
 *
 * The answers are read in the order they were asked, each only while the
 * run's deadline is not passed and the disk holds more than its margin: a run
 * passes its time bound by one answer's reading at most. An answer cut at the
 * size limit is left out under the rule too-large when the limit was the file
 * bound, and stops the reading when it was the room on the disk; the next run
 * asks it again.
 *
 * @param array $asked
 *   The part's queue lines that were asked, as their checked fields
 *   (provision_static_queue_fields()), keyed by their index in the round.
 * @param string $raw
 *   The folder the part's answers were written to.
 * @param array $pdone
 *   The highest page of each listing expanded so far in this run.
 *
 * @return array
 *   'next': the next round's new rows; 'stop': the index in the round of the
 *   first answer not read, -1 when all were; 'why': time or bytes.
 */
function provision_static_digest($job, $state, $asked, $raw, $log_file, &$seen, &$tally, &$pdone) {
  $out = array('next' => array(), 'stop' => -1, 'why' => '');
  $next = array();
  $pmax = array();
  $base_url = $job['scheme'] . '://' . $job['host'];
  $dropped = 0;
  $answers = provision_static_answers($log_file, $raw, $asked, $dropped);
  if ($dropped) {
    provision_static_tally($tally, 'answer-dropped', $dropped);
  }
  ksort($asked);
  foreach ($asked as $idx => $q) {
    if (time() >= $job['deadline']) {
      $out['stop'] = $idx;
      $out['why'] = 'time';
      break;
    }
    if (!provision_static_space_ok($job['next'], $job['bounds'])) {
      $out['stop'] = $idx;
      $out['why'] = 'bytes';
      break;
    }
    if (!isset($answers[$idx])) {
      continue;
    }
    list($code, $ctype, $fname, $redir, $size, $exit) = $answers[$idx];
    $req = $q[1];
    $page = $base_url . $req;
    if ($exit === 63 && empty($job['part_bound'])) {
      // Cut at the room left on the disk, not at the file bound.
      @unlink($fname);
      $out['stop'] = $idx;
      $out['why'] = 'bytes';
      break;
    }
    provision_static_tally($tally, 'requests');
    if ($exit === 63) {
      // Larger than the file bound: left out and named; a run with a larger
      // bound asks it again.
      provision_static_tally($tally, 'too-large');
      provision_static_row_capped($state, 'too-large.tsv', array($q[0], $q[1], $q[2], $q[3], sprintf('%.0f', $job['part_max_file'])), $tally, $q[0]);
      @unlink($fname);
      continue;
    }
    if ($exit !== 0) {
      // Cut off by the time limit, or never answered: not stored, listed as
      // failed with curl's own reason.
      provision_static_tally($tally, 'status:curl-' . $exit);
      provision_static_row($state, 'failed.tsv', array($q[0], 'curl:' . $exit, $q[2]));
      if (is_file($fname)) {
        @unlink($fname);
      }
      continue;
    }
    provision_static_tally($tally, 'status:' . (int) $code);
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
    $read = provision_static_answer_links($job['next'] . '/' . $name, $ctype, $page, $tally);
    foreach ($read['forms'] as $form) {
      provision_static_row_capped($state, 'forms.tsv', array(provision_static_field($form[0], 128), $req, provision_static_field($form[1], 256)), $tally);
    }
    if ($read['ajax']) {
      provision_static_row_capped($state, 'ajax.txt', array($req), $tally);
    }
    foreach ($read['links'] as $l) {
      provision_static_take_link($job, $state, $l[0], $l[1], $read['base'], $req, $seen, $next, $pmax, $tally);
    }
  }
  // Pager expansion: every page of a listing up to the highest one linked,
  // in the same round, so a pager walk does not spend the depth bound. Each
  // listing is walked once per run from where it stopped; at the items bound
  // the walk stops, and the first page left out is recorded once, which
  // brings the rest back when a later run has room.
  foreach ($pmax as $pp => $pn) {
    $k = isset($pdone[$pp]) ? $pdone[$pp] + 1 : 1;
    for (; $k <= $pn; $k++) {
      $pk = $pp . '?page=' . $k;
      if (isset($seen[$pk])) {
        continue;
      }
      if (count($seen) >= $job['bounds']['max_items']) {
        provision_static_tally($tally, 'bound:max-items', $pn - $k + 1);
        provision_static_row_capped($state, 'overflow.txt', array($pk, $pk, $pp, 'pager-expand'), $tally, $pk);
        break;
      }
      $seen[$pk] = 1;
      provision_static_tally($tally, 'pager-expanded');
      $next[] = array($pk, $pk, $pp, 'pager-expand');
    }
    $pdone[$pp] = $k - 1;
  }
  $out['next'] = $next;
  return $out;
}

/**
 * Start a run over: an empty state and an empty staging folder, seeded. The
 * starting points count against the items bound as they are queued.
 */
function provision_static_fetch_seed($job, $state) {
  provision_static_rmtree($state);
  provision_static_rmtree($job['next']);
  if (!provision_static_mkdir($state, 0700) || !provision_static_mkdir($job['next'], 0755)) {
    return FALSE;
  }
  provision_static_rows_begin($state, $job['bounds']);
  $tally = array();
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
      provision_static_row_capped($state, 'refused.tsv', array($r[1], $seed[0], $seed[1]), $tally, $r[1] . "\t" . $seed[0]);
      continue;
    }
    if ($seed[1] !== 'well-known') {
      provision_static_row_capped($state, 'starts.tsv', array($r[0], $seed[1]), $tally, $r[0]);
    }
    if (isset($seen[$r[0]])) {
      continue;
    }
    if (count($seen) >= $job['bounds']['max_items']) {
      provision_static_tally($tally, 'bound:max-items');
      provision_static_row_capped($state, 'overflow.txt', array($r[0], $r[1], $seed[1], $seed[1]), $tally, $r[0]);
      continue;
    }
    $seen[$r[0]] = array($r[0]);
    $queue[] = array($r[0], $r[1], $seed[1], $seed[1]);
  }
  provision_static_rows_put($state, 'seen.txt', $seen, FALSE);
  provision_static_rows_put($state, 'queue.0.txt', $queue, FALSE);
  provision_static_tally_write($state, $tally);
  $run = provision_static_run_read($state);
  $run['first_started'] = date('c');
  provision_static_run_write($state, $run);
  return TRUE;
}

/**
 * Take back the lines of a run file into the current round's queue, each
 * checked as a queue line is: overflow.txt (addresses the items bound left
 * out, while there is room) and too-large.tsv (files left out under a file
 * bound lower than this run's). The lines not taken are written back.
 */
function provision_static_take_back($job, $state, &$run, &$seen, &$tally, $cap) {
  $round = 'queue.' . $run['round'] . '.txt';
  $overflow = provision_static_lines($state, 'overflow.txt', $cap);
  if ($overflow && count($seen) < $job['bounds']['max_items']) {
    $back = array();
    $rest = array();
    foreach ($overflow as $line) {
      $f = provision_static_queue_fields($line, $job);
      if ($f === FALSE) {
        provision_static_tally($tally, 'queue-dropped');
        provision_static_row_capped($state, 'refused.tsv', array('queue-line', strtok($line, "\t"), 'overflow.txt'), $tally);
        continue;
      }
      if (isset($seen[$f[0]])) {
        continue;
      }
      if (count($seen) < $job['bounds']['max_items']) {
        $seen[$f[0]] = 1;
        $back[] = $f;
      }
      else {
        $rest[] = $f;
      }
    }
    if ($back) {
      provision_static_rows_put($state, $round, $back, TRUE);
      provision_static_seen_put($state, $back);
    }
    provision_static_rows_put($state, 'overflow.txt', $rest, FALSE);
    $GLOBALS['provision_static_rows']['count']['overflow.txt'] = count($rest);
  }
  $bound = provision_static_max_file($job['bounds']);
  $large = provision_static_lines($state, 'too-large.tsv', $cap);
  if ($large) {
    $back = array();
    $rest = array();
    foreach ($large as $line) {
      $c = explode("\t", $line);
      $f = (count($c) === 5) ? provision_static_queue_fields(implode("\t", array_slice($c, 0, 4)), $job) : FALSE;
      if ($f === FALSE || !preg_match('/^[0-9]{1,15}$/D', $c[4])) {
        provision_static_tally($tally, 'queue-dropped');
        provision_static_row_capped($state, 'refused.tsv', array('queue-line', strtok($line, "\t"), 'too-large.tsv'), $tally);
        continue;
      }
      if ((float) $c[4] < $bound) {
        $back[] = $f;
      }
      else {
        $rest[] = $c;
      }
    }
    if ($back) {
      provision_static_rows_put($state, $round, $back, TRUE);
    }
    provision_static_rows_put($state, 'too-large.tsv', $rest, FALSE);
    $GLOBALS['provision_static_rows']['count']['too-large.tsv'] = count($rest);
  }
}

/**
 * Run the fetch loop.
 *
 * @param array $job
 *   'next' (the staging folder), 'state' (the state folder), 'host',
 *   'scheme', 'connect', 'auth' (see provision_static_curl_head()),
 *   'bounds' (provision_static_bounds()), 'seeds' (array of array(address,
 *   kind): read only when the run starts over), 'fresh' (TRUE to start over
 *   even when a run is to be continued), 'user_list' (whether the pages
 *   below /user are left out, see provision_static_never_rules()) and
 *   'deadline' (a Unix time; when absent or 0, the time bound from now).
 *
 * @return array
 *   'end': complete, or incomplete:<bound> (depth, items, time, bytes,
 *   inodes, killed, or folders when a folder of the run could not be made);
 *   'rounds', 'requests' and 'seconds' of this run; 'continued': whether it
 *   went on from an earlier run.
 */
function provision_static_fetch($job) {
  $state = $job['state'];
  $job['rules'] = array(
    'host' => strtolower($job['host']),
    'scheme' => $job['scheme'],
    'max_len' => (int) $job['bounds']['max_len'],
    'max_seg' => (int) $job['bounds']['max_seg'],
    'max_repeat' => (int) $job['bounds']['max_repeat'],
    'user_list' => !empty($job['user_list']),
  );
  $continued = !$job['fresh'] && is_dir($state) && !is_link($state) && is_file($state . '/run.ini') && is_dir($job['next']) && !is_link($job['next']);
  if (!$continued && !provision_static_fetch_seed($job, $state)) {
    return array('end' => 'incomplete:folders', 'rounds' => 0, 'requests' => 0, 'seconds' => 0, 'continued' => FALSE);
  }
  if ($continued) {
    provision_static_rows_begin($state, $job['bounds']);
  }
  $cap = provision_static_rows_cap($job['bounds']);
  // The copy's files are readable by the web server and writable by the
  // account's system user only, whatever the umask of the task.
  $umask = umask(022);
  $t0 = time();
  $job['deadline'] = !empty($job['deadline']) ? (int) $job['deadline'] : $t0 + (int) $job['bounds']['max_seconds'];
  $run = provision_static_run_read($state);
  $run['runs'] = (int) $run['runs'] + 1;
  provision_static_run_write($state, $run);
  $tally = provision_static_tally_read($state);
  if ($continued) {
    // The other counters add up over the runs of one copy; a bound says what
    // stopped this run, so an earlier run's does not carry over.
    foreach (array_keys($tally) as $key) {
      if (strpos($key, 'bound:') === 0) {
        unset($tally[$key]);
      }
    }
  }
  $seen = array();
  foreach (provision_static_lines($state, 'seen.txt', $cap) as $key) {
    $seen[$key] = 1;
  }
  if ($continued) {
    provision_static_take_back($job, $state, $run, $seen, $tally, $cap);
  }
  $pdone = array();
  $requests = 0;
  $rounds = 0;
  $end = '';
  while ($end === '') {
    $r = (int) $run['round'];
    $queue = provision_static_lines($state, 'queue.' . $r . '.txt', $cap);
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
      if (!provision_static_has_rows($state, 'queue.' . ($r + 1) . '.txt')) {
        $end = 'complete';
      }
      continue;
    }
    if ($r >= $job['bounds']['depth']) {
      $end = 'incomplete:depth';
      continue;
    }
    if (time() >= $job['deadline']) {
      $end = 'incomplete:time';
      continue;
    }
    if (!provision_static_load_wait($job['bounds'], $job['deadline'], $state)) {
      $end = 'incomplete:time';
      continue;
    }
    // One part of the round, one curl process, sized by the room on the
    // disk and the time left.
    $size = provision_static_part_size($job['bounds'], provision_static_room($job['next'], $job['bounds']), $job['deadline'] - time());
    if ($size['n'] < 1) {
      $end = 'incomplete:' . $size['why'];
      continue;
    }
    $part = array_slice($queue, $pos, $size['n'], TRUE);
    $raw = $state . '/raw';
    provision_static_rmtree($raw);
    if (!provision_static_mkdir($raw, 0700)) {
      $end = 'incomplete:folders';
      continue;
    }
    $cfg = provision_static_curl_head($job, $size['max_time']);
    $cfg[] = 'max-filesize = ' . sprintf('%.0f', $size['max_file']);
    $job['part_bound'] = $size['bound'];
    $job['part_max_file'] = $size['max_file'];
    $base_url = $job['scheme'] . '://' . $job['host'];
    // Each line is checked again as it is read: a line that is not one the
    // engine would write for this site is dropped, not asked.
    $asked = array();
    foreach ($part as $i => $line) {
      $f = provision_static_queue_fields($line, $job);
      if ($f === FALSE) {
        provision_static_tally($tally, 'queue-dropped');
        provision_static_row_capped($state, 'refused.tsv', array('queue-line', strtok($line, "\t"), 'queue.' . $r . '.txt'), $tally);
        continue;
      }
      $asked[$i] = $f;
      $cfg[] = 'url = ' . provision_static_curl_quote($base_url . $f[1]);
      $cfg[] = 'output = ' . provision_static_curl_quote($raw . '/' . $i);
    }
    $rc = 0;
    $rs = microtime(TRUE);
    $dig = array('next' => array(), 'stop' => -1, 'why' => '');
    if ($asked) {
      $cfg_file = $state . '/curl.cfg';
      file_put_contents($cfg_file, implode("\n", $cfg) . "\n");
      @chmod($cfg_file, 0600);
      $rc = provision_static_curl_exec($cfg_file, $state . '/curl.log', $state . '/curl.err');
      @unlink($cfg_file);
      if ($rc >= 128) {
        // Killed: the part is discarded, the next run asks it again.
        provision_static_rmtree($raw);
        provision_static_row($state, 'rounds.log', array('round ' . $r . ' part at ' . $pos . ' killed (curl exit ' . $rc . ') at ' . date('c')));
        $end = 'incomplete:killed';
        continue;
      }
      $dig = provision_static_digest($job, $state, $asked, $raw, $state . '/curl.log', $seen, $tally, $pdone);
    }
    $new = $dig['next'];
    if ($new) {
      provision_static_rows_put($state, 'queue.' . ($r + 1) . '.txt', $new, TRUE);
      provision_static_seen_put($state, $new);
    }
    provision_static_rmtree($raw);
    // An answer the part did not read is asked again by the next run.
    $done = ($dig['stop'] >= 0) ? $dig['stop'] - $pos : count($part);
    $requests += count($asked);
    $run['pos'] = $pos + $done;
    $run['requests'] = (int) $run['requests'] + count($asked);
    provision_static_run_write($state, $run);
    provision_static_tally_write($state, $tally);
    provision_static_row($state, 'rounds.log', array(sprintf('round %d part %d-%d curl_rc=%d seconds=%.1f next=%d%s',
      $r, $pos, $pos + $done, $rc, microtime(TRUE) - $rs, count($new), $dig['why'] !== '' ? ' stopped=' . $dig['why'] : '')));
    drush_log(dt('Static copy: round @round, @done of @all addresses asked.', array(
      '@round' => $r + 1,
      '@done' => $pos + $done,
      '@all' => count($queue),
    )), 'info');
    if ($dig['stop'] >= 0) {
      $end = 'incomplete:' . $dig['why'];
    }
  }
  if ($end === 'complete' && provision_static_has_rows($state, 'overflow.txt')) {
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
