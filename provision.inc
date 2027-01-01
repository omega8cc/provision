<?php
/**
 * @file
 * The provisioning framework API.
 *
 * API functions that are used by the provisioning framework to provide
 * structure to the provisioning modules.
 */

require_once __DIR__ . '/vendor/autoload.php';

drush_errors_on();

/**
 * Return an instance of the provision autoloader.
 *
 * This will instiatate an instance if it needs to.
 */
function provision_autoload() {
  static $instance = NULL;

  if (is_null($instance)) {
    $instance = new \Composer\Autoload\ClassLoader();
    // Activate the autoloader.
    $instance->register();
  }

  return $instance;
}

/**
 * Register a PECL style prefix with the provision autoloader.
 *
 * @param string $prefix
 *   The class prefix to register.
 * @param string $dir
 *   The directory to search for the classes in.
 * @param bool $prepend
 *   If the directory should be searched first for the classes in the given
 *   prefix, set this to TRUE, otherwise, the default, FALSE, is fine.
 */
function provision_autoload_register_prefix($prefix, $dir, $prepend = FALSE) {

  // Get any current directories set for this prefix.
  $current_prefixes = provision_autoload()->getPrefixes();
  if (isset($current_prefixes[$prefix])) {
    $dirs = $current_prefixes[$prefix];
  }
  else {
    $dirs = array();
  }

  // Now add the new one.
  if ($prepend) {
    array_unshift($dirs, $dir);
  }
  else {
    array_push($dirs, $dir);
  }

  // Set the prefixes.
  provision_autoload()->add($prefix, $dirs);
}

// Add our prefix to the autoloader.
provision_autoload_register_prefix('Provision_', dirname(__FILE__));

/**
 * Return the directory containing the file a class is defined in.
 *
 * @param string $class_name
 *   The class name to search for.
 *
 * @return string
 *   A directory if the class can be found or an empty string if not.
 */
function provision_class_directory($class_name) {
  return dirname(provision_class_file($class_name));
}

/**
 * Return the file a class is defined in.
 *
 * @param string $class_name
 *   The class name to search for.
 *
 * @return string
 *   A file if the class can be found or an empty string if not.
 */
function provision_class_file($class_name) {
  if (class_exists($class_name)) {
    $reflect = new reflectionClass($class_name);
    return $reflect->getFilename();
  }
  return '';
}

/**
 * Detect a Backdrop CMS platform/site root.
 *
 * Positive signal, matching BackdropBoot::valid_root() and bee's bee_find_root():
 * a root index.php + core/includes/bootstrap.inc + core/misc/backdrop.js, and NO
 * root autoload.php (which would mark a Composer-managed Drupal whose real docroot
 * is web/). Keyed on the codebase root, so it is FALSE for a server context (the
 * aegir root is not a Backdrop codebase) and FALSE for every Drupal tree -- which
 * makes every guard that calls it a no-op on non-Backdrop platforms (the drupal-
 * layer edits stay inert on the public merge path).
 *
 * @param $context
 *   A codebase root path (string), or a Provision context (site or platform)
 *   whose ->root is the platform docroot. Defaults to the active d(). A site
 *   context carries the platform root in ->root, so a single ->root test covers
 *   both platform and site contexts.
 * @return
 *   TRUE if the resolved root is a Backdrop root, FALSE otherwise (including for
 *   any non-string or empty root).
 */
function provision_platform_is_backdrop($context = NULL) {
  static $cache = array();
  if (is_null($context)) {
    $context = d();
  }
  $root = '';
  if (is_string($context)) {
    $root = $context;
  }
  elseif (is_object($context) && isset($context->root)) {
    $root = $context->root;
  }
  if (!is_string($root) || $root === '') {
    return FALSE;
  }
  if (!isset($cache[$root])) {
    $is_backdrop = FALSE;
    if (is_dir($root)
      && file_exists($root . '/index.php')
      && file_exists($root . '/core/includes/bootstrap.inc')
      && file_exists($root . '/core/misc/backdrop.js')
      && !file_exists($root . '/autoload.php')) {
      $is_backdrop = TRUE;
    }
    $cache[$root] = $is_backdrop;
  }
  return $cache[$root];
}

/**
 * Detect a Textpattern (TXP) platform/site root.
 *
 * Positive signal: root index.php + css.php + textpattern/lib/constants.php +
 * textpattern/index.php (the shared-core admin entry). Negative discriminators:
 * NO root core/ (Drupal 8+/Backdrop shape) and NO root autoload.php (Composer-
 * managed Drupal). Keyed on the codebase root exactly like
 * provision_platform_is_backdrop(): FALSE for server contexts and for every
 * Drupal/Backdrop tree, so every guard that calls it is a no-op on non-TXP
 * platforms and the shared-layer edits stay inert on the public merge path.
 *
 * @param $context
 *   A codebase root path (string), or a Provision context whose ->root is the
 *   platform docroot. Defaults to the active d().
 * @return
 *   TRUE if the resolved root is a Textpattern root, FALSE otherwise.
 */
function provision_platform_is_txp($context = NULL) {
  static $cache = array();
  if (is_null($context)) {
    $context = d();
  }
  $root = '';
  if (is_string($context)) {
    $root = $context;
  }
  elseif (is_object($context) && isset($context->root)) {
    $root = $context->root;
  }
  if (!is_string($root) || $root === '') {
    return FALSE;
  }
  if (!isset($cache[$root])) {
    $is_txp = FALSE;
    if (is_dir($root)
      && file_exists($root . '/index.php')
      && file_exists($root . '/css.php')
      && file_exists($root . '/textpattern/index.php')
      && file_exists($root . '/textpattern/lib/constants.php')
      && !is_dir($root . '/core')
      && !file_exists($root . '/autoload.php')) {
      $is_txp = TRUE;
    }
    $cache[$root] = $is_txp;
  }
  return $cache[$root];
}

/**
 * Detect a Grav 2 platform/site root (a capsule or the platform seed).
 *
 * Positive signal: root index.php + bin/grav + system/defines.php carrying
 * GRAV_VERSION (the file Grav documents as include-safe standalone; the version
 * is regex-readable with no CMS bootstrap). Negative discriminators: NO root
 * core/ (Drupal 8+/Backdrop shape). NB the Backdrop-style !autoload.php test
 * is deliberately absent -- a Grav root has no root autoload.php either, but
 * relying on that would couple the detectors; system/defines.php is already
 * distinctive (absent in every Drupal/Backdrop/TXP tree). Keyed on the
 * codebase root exactly like provision_platform_is_backdrop(): FALSE for
 * server contexts and every non-Grav tree, so every guard that calls it is a
 * no-op on non-Grav platforms and the shared-layer edits stay inert on the
 * public merge path. A site context's ->root is the PLATFORM root (the capsule
 * lives at sites/<uri>/ inside it), which is itself a Grav tree -- one ->root
 * test covers both context types.
 */
/**
 * The site's database credentials as nginx variables, for the shared
 * vhost include: locations there that declare their own fastcgi_param set
 * (which cancels the inheritance of the server level fastcgi_param lines)
 * read them back through these. urlencode()d exactly as the server level
 * lines are, so the cloaked settings.php decodes one source. The include
 * declares the variables empty and the vhost sets them after the include,
 * since set directives apply in their textual order.
 */
function provision_nginx_db_set_lines($db_type, $db_name, $db_user, $db_passwd, $db_host, $db_port) {
  $values = array(
    'db_type' => urlencode($db_type),
    'db_name' => urlencode($db_name),
    'db_user' => implode('@', array_map('urlencode', explode('@', $db_user))),
    'db_passwd' => urlencode($db_passwd),
    'db_host' => urlencode($db_host),
    'db_port' => urlencode($db_port),
  );
  $out = '';
  foreach ($values as $key => $value) {
    $out .= "  set \$boa_" . $key . " \"" . $value . "\";\n";
  }
  $out .= "  set \$boa_db_creds_urlencoded \"1\";\n";
  return $out;
}

function provision_platform_is_grav($context = NULL) {
  static $cache = array();
  if (is_null($context)) {
    $context = d();
  }
  $root = '';
  if (is_string($context)) {
    $root = $context;
  }
  elseif (is_object($context) && isset($context->root)) {
    $root = $context->root;
  }
  if (!is_string($root) || $root === '') {
    return FALSE;
  }
  if (!isset($cache[$root])) {
    $is_grav = FALSE;
    if (is_dir($root)
      && file_exists($root . '/index.php')
      && file_exists($root . '/bin/grav')
      && file_exists($root . '/system/defines.php')
      && !is_dir($root . '/core')) {
      $is_grav = TRUE;
    }
    $cache[$root] = $is_grav;
  }
  return $cache[$root];
}

/**
 * Detect a static copies platform/site root.
 *
 * The platform BOA makes for each account to hold the static copies of
 * retired sites: no code at all, one directory per site under sites/<uri>/
 * whose html/ folder is served as it is. Positive signal: the marker file
 * boa-static-copies.info at the root. Negative discriminators: NO root
 * index.php and NO root core/, so no Drupal, Backdrop, Grav or Textpattern
 * tree is ever taken for one, whatever file is put into it.
 *
 * A cheap test of what a folder is for, as the Drupal layer's guards need,
 * never of whether it is safe to write into: every static task proves the
 * platform by its path, and its copy's folders, before it writes
 * (_provision_static_platform_why() and _provision_static_chain_why()).
 *
 * @param $context
 *   A codebase root path (string), or a Provision context whose ->root is the
 *   platform root. Defaults to the active d().
 * @return
 *   TRUE if the resolved root is a static copies root, FALSE otherwise.
 */
function provision_platform_is_static($context = NULL) {
  static $cache = array();
  if (is_null($context)) {
    $context = d();
  }
  $root = '';
  if (is_string($context)) {
    $root = $context;
  }
  elseif (is_object($context) && isset($context->root)) {
    $root = $context->root;
  }
  if (!is_string($root) || $root === '') {
    return FALSE;
  }
  if (!isset($cache[$root])) {
    $is_static = FALSE;
    if (is_dir($root)
      && is_file($root . '/boa-static-copies.info')
      && !file_exists($root . '/index.php')
      && !is_dir($root . '/core')) {
      $is_static = TRUE;
    }
    $cache[$root] = $is_static;
  }
  return $cache[$root];
}

/**
 * Union guard: is this a non-Drupal-lineage ("foreign") CMS root?
 *
 * The Drupal-layer hooks carry ONE added early-return on this union instead of
 * a per-CMS line at every seam, so each later CMS wires itself in HERE (a
 * single OR) with zero re-sweeps of the shared files. Backdrop is deliberately
 * NOT in the union: its per-seam guards shipped first and stay untouched (the
 * pure-addition rule for the public merge path).
 */
function provision_platform_is_foreign_cms($context = NULL) {
  return provision_platform_is_txp($context)
    || provision_platform_is_grav($context)
    || provision_platform_is_static($context);
}

/**
 * Waits while BOA's scheduled cron of this site may still be running.
 *
 * The scheduled cron of a Drupal 9.5+ site may run 540 s in its account's
 * cron-only pool, and the panel's cron queue marks such a call with a file
 * in the account's .tmp while it is open (hosting_cron_queue()). A Migrate,
 * Clone, Restore or Delete begun meanwhile would back up, move or drop the
 * site under a cron still writing to it, so it waits for the mark to go, at
 * most 600 s, the call's own limit. A mark older than that was left by a
 * queue run that ended without removing it and is not waited for. Waiting is
 * all a task can do: the pool's workers run as the web user, which the
 * account's own user can neither see nor end.
 *
 * @param string $task
 *   The task's name, for the log.
 */
function provision_cron_long_wait($task) {
  if (d()->type !== 'site' || empty(d()->uri)) {
    return;
  }
  $home = isset($_SERVER['HOME']) ? $_SERVER['HOME'] : getenv('HOME');
  if (!is_string($home) || $home === '') {
    return;
  }
  // The queue's own choice of folder (hosting_cron_queue()).
  $dir = rtrim($home, '/') . '/.tmp/';
  if (!is_readable($dir)) {
    $dir = '/tmp/';
  }
  $mark = $dir . '.cron-long.' . d()->uri . '.run';
  $limit = 600;
  $start = time();
  $said = FALSE;
  while (TRUE) {
    clearstatcache();
    $mtime = @filemtime($mark);
    if ($mtime === FALSE || time() - $mtime >= $limit) {
      break;
    }
    if (time() - $start >= $limit) {
      drush_log(dt('CRON/LONG @task of @uri goes on after @sec s: the scheduled cron call is still marked open', array('@task' => $task, '@uri' => d()->uri, '@sec' => $limit)), 'warning');
      break;
    }
    if (!$said) {
      drush_log(dt('CRON/LONG @task of @uri waits for its scheduled cron, which may run up to 540 s in the cron-only pool', array('@task' => $task, '@uri' => d()->uri)), 'ok');
      $said = TRUE;
    }
    sleep(5);
  }
}

/**
 * @defgroup sitedata Site data management utility functions.
 * @{
 * The provision framework maintains a site.php file in the sites directory, to maintain additional
 * information from the front end, as well as providing a change history of setting changes.
 *
 * These functions load, save and manage changes made to the site data. This data has diagnostic and infrastructure
 * values, that allow sites to be more easily moved between different provisioned platforms.
 */

/**
 * Make a determination whether or not the given host is local or not.
 *
 * We needed to fork this from drush core to handle the case sensitivity in host names.
 *
 * @param host
 *   A hostname, 'localhost' or '127.0.0.1'.
 *
 * @return
 *   True if the host is local.
 */
function provision_is_local_host($host) {
  $host = strtolower($host);
  // In order for this to work right, you must use 'localhost' or '127.0.0.1'
  // or the machine returned by 'uname -n' for your 'remote-host' entry in
  // your site alias.  Note that sometimes 'uname -n' does not return the
  // correct value.  To fix it, put the correct hostname in /etc/hostname
  // and then run 'hostname -F /etc/hostname'.
  return ($host == 'localhost') ||
    ($host == '127.0.0.1') ||
    (gethostbyname($host) == '127.0.0.1') ||
    (gethostbyname($host) == '127.0.1.1') || // common setting on
                                             // ubuntu and friends
    ($host == strtolower(php_uname('n'))) ||
    ($host == provision_fqdn());
}

function genRandStrUnlock($length = 12) {
  return substr(str_shuffle(str_repeat($x='0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ', ceil($length/strlen($x)) )),1,$length);
}

/**
 * The hash salt a settings.php written by Aegir already carries, or ''.
 *
 * A site's settings.php is rewritten by every Verify, Backup, Restore, Clone
 * and Migrate, and the writers keep the salt the site has: a new one on each
 * write voided every outstanding one-time login link, form and CSRF token,
 * image and asset token, and whatever the site encrypted with it. The file
 * about to be replaced can be the tenant's to plant, so it is parsed, never
 * included, and only the exact line the settings templates write is taken:
 * one assignment at the start of a line, a value from the base64url
 * alphabet, the closing quote and semicolon. No quote or backslash can ride
 * back into the new file. A file that is a link, carries two assignments or
 * any other form answers '', and the writer draws a new salt.
 *
 * @return string
 *   The salt, or '' when the file has none this reader accepts.
 */
function _provision_settings_hash_salt_read($file) {
  if (is_link($file) || !is_file($file) || !is_readable($file)) {
    return '';
  }
  // A settings.php is a few kilobytes; one a tenant inflated is not read.
  $size = @filesize($file);
  if ($size === FALSE || $size > 1048576) {
    return '';
  }
  $contents = @file_get_contents($file);
  if (!is_string($contents) || $contents === '') {
    return '';
  }
  $matches = array();
  if (preg_match_all('/^[ \t]*\$settings\[\'hash_salt\'\][ \t]*=[ \t]*\'([A-Za-z0-9_-]{43,128})\';[ \t]*$/m', $contents, $matches) !== 1) {
    return '';
  }
  return $matches[1][0];
}

/**
 * The codebase's psr/log package directory, resolved the way the lock and
 * unlock bodies resolve every vendor path: <root>/vendor first, then the
 * composer layout that keeps vendor/ above the docroot. '' when there is
 * none.
 */
function _provision_psr_log_dir($root) {
  return _provision_first_existing(array(
    $root . '/vendor/psr/log',
    $root . '/../vendor/psr/log',
  ));
}

/**
 * Whether every Drush 8 on this box binds the typed psr/log interface.
 *
 * From PHP 8.0 on, a Drush 8 that carries includes/psr_log.inc binds the
 * psr/log 2.0 interface and logger base before anything else, and a stock
 * Drupal 10 or 11 core with the codebase's own psr/log 3 loads in it as it
 * is. The lock then needs neither the psr/log copy nor the core logger
 * patch, and takes both off a tree an earlier lock left them on. That holds
 * only while every Drush 8 that can bootstrap a site here does it: the
 * system copy (a tenant's drush8, BOA's own scripts, the commands a task
 * runs), the master copy, the account's own (its task queue) and the one
 * running. Different passes refresh them, so each copy present is read for
 * the binder, its call at preflight and the three files it loads. This
 * process must have bound the typed interface itself, which also rules out
 * PHP below 8.0. Anything else keeps the copy and the patch.
 *
 * @return bool
 *   TRUE when the lock can leave psr/log and the core logger files stock.
 */
function _provision_drush8_psr_log_typed() {
  static $typed = NULL;
  if ($typed !== NULL) {
    return $typed;
  }
  $typed = FALSE;
  if (PHP_VERSION_ID < 80000 || !interface_exists('Psr\Log\LoggerInterface', FALSE)) {
    return $typed;
  }
  $method = new ReflectionMethod('Psr\Log\LoggerInterface', 'log');
  $params = $method->getParameters();
  if (!isset($params[1]) || !$params[1]->hasType()) {
    drush_log(dt('PSR/LOG the Drush 8 at @copy binds the untyped psr/log; the lock keeps the psr/log copy and the core logger patch', array('@copy' => DRUSH_BASE_PATH)), 'info');
    return $typed;
  }
  $copies = array('/opt/tools/drush/8/drush', '/var/aegir/drush', DRUSH_BASE_PATH);
  $user = provision_current_user();
  if ($user !== 'aegir' && preg_match('/^[a-z][a-z0-9_.-]*$/', (string) $user)) {
    $copies[] = '/data/disk/' . $user . '/tools/drush';
  }
  $needs = array(
    'includes/psr_log.inc',
    'lib/psr-log-2/src/LoggerInterface.php',
    'lib/psr-log-2/src/LoggerTrait.php',
    'lib/psr-log-2/src/AbstractLogger.php',
  );
  foreach (array_unique($copies) as $copy) {
    if (!is_file($copy . '/drush.php')) {
      continue;
    }
    $missing = '';
    foreach ($needs as $rel) {
      if (!is_file($copy . '/' . $rel)) {
        $missing = $rel;
        break;
      }
    }
    $preflight = @file_get_contents($copy . '/includes/preflight.inc');
    if ($missing === '' && (!is_string($preflight) || strpos($preflight, 'drush_psr_log_bind()') === FALSE)) {
      $missing = 'the drush_psr_log_bind() call in includes/preflight.inc';
    }
    if ($missing !== '') {
      drush_log(dt('PSR/LOG the Drush 8 at @copy does not bind the typed psr/log yet (no @file); the lock keeps the psr/log copy and the core logger patch until every Drush 8 on this box does', array('@copy' => $copy, '@file' => $missing)), 'info');
      return $typed;
    }
  }
  $typed = TRUE;
  return $typed;
}

/**
 * Whether the lock leaves this codebase's psr/log and core logger files stock.
 *
 * See _provision_lock_stock_regime(): TRUE only for 'typed'.
 *
 * @return bool
 *   TRUE when the locked state of this tree is the stock one.
 */
function _provision_lock_keeps_stock($root) {
  return _provision_lock_stock_regime($root) === 'typed';
}

/**
 * Which locked state a Drupal 10+ tree takes now, and why.
 *
 * - 'untyped': a Drush 8 here still binds the untyped psr/log (see
 *   _provision_drush8_psr_log_typed()); the lock keeps the psr/log copy and
 *   the core logger patch.
 * - 'typed': the lock leaves psr/log and the core logger files stock, and
 *   gives them back to a tree an earlier lock de-typed.
 * - 'typed-refused': the lock already failed to give them back to this very
 *   tree (core logger files the core patch does not reverse on, a genuine
 *   psr/log that could not be put back, stock copies to serve the web while
 *   it converts that it could not build); the note beside the stock copies
 *   says so. The tree keeps the de-typed lock, and reads locked in it,
 *   instead of sending every task through the lock body again; a new core,
 *   an edited file or a psr/log put back by hand is a new tree and is tried
 *   again.
 * - 'typed-deferred': the tree is de-typed and a served site may still have
 *   its de-typed files in PHP-FPM's opcache, so converting it now could mix
 *   them with the ones that replace them (see _provision_lock_stock_defer()).
 *   It keeps the de-typed lock, with no refusal note, and the next task that
 *   asks for the lock tries again.
 * In each state, a longer opcache.revalidate_freq the sites of a tree in the
 * lock's de-typed form run with is noted first (_provision_lock_stock_freq()).
 *
 * @param string $root
 *   The docroot.
 * @param string $why
 *   Set to the reason of a deferral, '' otherwise.
 *
 * @return string
 *   'untyped', 'typed', 'typed-refused' or 'typed-deferred'.
 */
function _provision_lock_stock_regime($root, &$why = NULL) {
  $why = '';
  // Whatever the Drush 8 copies bind and whatever becomes of the tree, a
  // longer revalidate time its sites run with is noted first: a site that
  // leaves the platform before the tree can be converted still counts then.
  if (_provision_lock_tree_detyped($root)) {
    _provision_lock_stock_freq($root);
  }
  if (!_provision_drush8_psr_log_typed()) {
    return 'untyped';
  }
  $dir = _provision_core_logger_stock_dir($root);
  if ($dir !== '') {
    $refused = @file_get_contents($dir . '.refused');
    if (is_string($refused) && trim($refused) === trim(_provision_lock_stock_tree_mark($root))) {
      return 'typed-refused';
    }
  }
  $why = _provision_lock_stock_defer($root);
  return ($why === '') ? 'typed' : 'typed-deferred';
}

/**
 * Whether a tree carries the lock's de-typed form where the settings.php
 * block reads it: the psr/log interface and RfcLoggerTrait.php both read
 * de-typed. While they do, the block in each site's settings.php serves the
 * web the stock classes from the copies beside the package; once either
 * reads typed it steps aside and the web loads the tree's own files.
 */
function _provision_lock_tree_detyped($root) {
  $log = _provision_psr_log_dir($root);
  return $log !== ''
    && _provision_psr_log_detyped($log) === TRUE
    && _provision_core_logger_typed($root . '/core/lib/Drupal/Core/Logger/RfcLoggerTrait.php') === FALSE;
}

/**
 * Seconds a de-typed tree waits, after the last change that can have had a
 * served site load its logger files from the tree, before it is converted.
 *
 * PHP-FPM's opcache checks a compiled file against the disk again only in a
 * request that starts more than opcache.revalidate_freq seconds after the
 * request that last checked it, the frequency being the one in force in that
 * earlier request when it checked. A site's settings.php is checked before
 * anything in the request can change the frequency, so the pool's 60 s
 * applies to it: one rewritten at T can still run in its old form in a
 * request that starts at T+60. What that request loads after BOA's global
 * settings ran is checked with the frequency they set (60 on a live URL, 180
 * on a /civicrm one, 0 on a dev URL), or with the one the site's own
 * settings set after them (see _provision_lock_stock_sites()), and can stay
 * unchecked until T+60+$freq. The settle time adds 60 s of margin to that.
 *
 * @param int $freq
 *   The longest opcache.revalidate_freq a request on the platform can run
 *   with; never taken below BOA's own 180.
 *
 * @return int
 *   Seconds.
 */
function _provision_lock_stock_settle($freq = 180) {
  return 60 + max(180, (int) $freq) + 60;
}

/**
 * The largest opcache.revalidate_freq a settings file sets, read as the
 * number written after the name in it (ini_set('opcache.revalidate_freq',
 * '600')); -1 when it names none, cannot be read, or is over 1 MB. A value
 * the file computes is not read.
 */
function _provision_lock_stock_freq_in($file) {
  if (!is_file($file) || !is_readable($file)) {
    return -1;
  }
  $size = @filesize($file);
  if ($size === FALSE || $size > 1048576) {
    return -1;
  }
  $body = @file_get_contents($file);
  $found = array();
  if (!is_string($body) || !preg_match_all('/opcache\.revalidate_freq[\'"]\s*,\s*[\'"]?\s*([0-9]+)/', $body, $found)) {
    return -1;
  }
  $freq = -1;
  foreach ($found[1] as $value) {
    $value = (strlen($value) > 9) ? 999999999 : (int) $value;
    if ($value > $freq) {
      $freq = $value;
    }
  }
  return $freq;
}

/**
 * The vhost directory of the instance's web server, '' when it cannot be
 * read off the server context.
 */
function _provision_lock_stock_vhostd() {
  $server = d('@server_master');
  if (is_object($server) && !empty($server->http_vhostd_path) && is_string($server->http_vhostd_path)) {
    return $server->http_vhostd_path;
  }
  return '';
}

/**
 * When a site's vhost became the one Disable writes, or 0 while it is not.
 *
 * That vhost serves a static page from outside the platform and never passes
 * a request to PHP, so nothing of the platform is loaded for the site; it
 * stopped loading anything when Disable wrote the vhost. Read as the task
 * asks, not from the snapshot: an Enable that rewrites the vhost makes the
 * site a served one again at once. 0 too when the vhost cannot be read.
 */
function _provision_lock_stock_disabled($vhostd, $sub) {
  if ($vhostd === '') {
    return 0;
  }
  $vhost = @file_get_contents($vhostd . '/' . $sub);
  if (!is_string($vhost) || strpos($vhost, '### Do not reveal Aegir front-end URL here.') === FALSE) {
    return 0;
  }
  return max(1, (int) @filemtime($vhostd . '/' . $sub));
}

/**
 * The site directories of a platform: each directory under sites/ with a
 * settings.php, neither 'default' nor 'all', nor a link; sorted.
 */
function _provision_lock_stock_site_dirs($root) {
  $subs = array();
  $dir = @opendir($root . '/sites');
  if ($dir === FALSE) {
    return $subs;
  }
  while (FALSE !== ($sub = readdir($dir))) {
    if ($sub === '.' || $sub === '..' || $sub === 'default' || $sub === 'all') {
      continue;
    }
    $path = $root . '/sites/' . $sub;
    if (is_link($path) || !is_file($path . '/settings.php')) {
      continue;
    }
    $subs[] = $sub;
  }
  closedir($dir);
  sort($subs);
  return $subs;
}

/**
 * The longest opcache.revalidate_freq a request on a platform can run with,
 * as this process first read it, and the note that keeps it.
 *
 * The largest of BOA's own 180 (a /civicrm request, see
 * _provision_lock_stock_settle()) and any number an ini_set() of
 * opcache.revalidate_freq sets in the files a site's settings.php loads
 * after BOA's global settings: the server's settings.global.inc and
 * override.global.inc, the platform's sites/all/platform.settings.php and
 * sites/all/settings.php, and each site's settings.php and
 * local.settings.php.
 *
 * A frequency above 180 is noted beside the stock copies (._orig_core.freq,
 * once the lock has kept a pristine psr/log or stock copies there, or an
 * earlier unlock left the pristine psr/log inside the package) and
 * counts until the tree converts, so a site that set it keeps counting after
 * it left the platform. It is read and noted by every task that asks for
 * the lock state of a de-typed tree (_provision_lock_stock_regime()) or
 * writes a settings.php in one, whatever the Drush 8 copies bind, whether
 * the tree was refused and whether its pristine psr/log is there. A value
 * only a site removed before any such task read it had set is not noted. A
 * longer value raises the note; creating the note changes vendor/psr, one
 * of the gate's marks, and raising it does not.
 *
 * Read once per platform and process, before a settings.php is written (see
 * _provision_lock_stock_sites()).
 *
 * @return array
 *   'freq': seconds; 'from': the file that sets it, '' when it is BOA's own.
 */
function _provision_lock_stock_freq($root) {
  static $seen = array();
  $real = realpath($root);
  $key = ($real !== FALSE) ? $real : rtrim($root, '/');
  if (isset($seen[$key])) {
    return $seen[$key];
  }
  $files = array(
    '/data/conf/settings.global.inc',
    '/data/conf/override.global.inc',
    $root . '/sites/all/platform.settings.php',
    $root . '/sites/all/settings.php',
  );
  foreach (_provision_lock_stock_site_dirs($root) as $sub) {
    $files[] = $root . '/sites/' . $sub . '/settings.php';
    $files[] = $root . '/sites/' . $sub . '/local.settings.php';
  }
  $freq = 180;
  $from = '';
  foreach ($files as $file) {
    $set = _provision_lock_stock_freq_in($file);
    if ($set > $freq) {
      $freq = $set;
      $from = $file;
    }
  }
  $log = _provision_psr_log_dir($root);
  if ($log !== '') {
    $psr = dirname($log);
    $note = $psr . '/._orig_core.freq';
    $kept = @file_get_contents($note);
    $found = array();
    $kept_freq = (is_string($kept) && preg_match('/^([0-9]{1,9}) (.*)$/m', $kept, $found)) ? (int) $found[1] : 0;
    if ($kept_freq > $freq) {
      $freq = $kept_freq;
      $from = $found[2];
    }
    elseif ($freq > 180 && $freq > $kept_freq && (is_dir($psr . '/._orig_log') || is_dir($log . '/._orig_log') || is_dir($psr . '/._orig_core'))) {
      @file_put_contents($note, $freq . ' ' . $from . "\n");
    }
  }
  $seen[$key] = array('freq' => $freq, 'from' => $from);
  return $seen[$key];
}

/**
 * The sites of a platform as the stock-copy gate first saw them in this
 * process, and the longest opcache.revalidate_freq their requests can run
 * with (_provision_lock_stock_freq()).
 *
 * Each site directory (_provision_lock_stock_site_dirs()) is one site:
 * whether its settings.php carries the block that serves the web from the
 * stock copies, and that file's mtime.
 *
 * Read once per platform and process, and before the task writes a
 * settings.php (_provision_drupal_create_settings_file() asks first): a site
 * Verify rewrites its own settings.php before it locks, and the gate must
 * judge the file PHP-FPM may still be running, not the one just written. A
 * site created by this process was never served before, so it is not missed.
 *
 * @return array
 *   'sites': site directory => array('block' => bool, 'mtime' => int),
 *   sorted; 'freq': seconds; 'freq_from': the file that sets the frequency,
 *   '' when it is BOA's own.
 */
function _provision_lock_stock_sites($root) {
  static $seen = array();
  $real = realpath($root);
  $key = ($real !== FALSE) ? $real : rtrim($root, '/');
  if (isset($seen[$key])) {
    return $seen[$key];
  }
  $sites = array();
  foreach (_provision_lock_stock_site_dirs($root) as $sub) {
    $path = $root . '/sites/' . $sub;
    $body = @file_get_contents($path . '/settings.php');
    $sites[$sub] = array(
      'block' => is_string($body) && strpos($body, "'/._orig_core/'") !== FALSE,
      'mtime' => (int) @filemtime($path . '/settings.php'),
    );
  }
  $freq = _provision_lock_stock_freq($root);
  $seen[$key] = array('sites' => $sites, 'freq' => $freq['freq'], 'freq_from' => $freq['from']);
  return $seen[$key];
}

/**
 * Read a de-typed platform for the stock-copy gate before a settings.php is
 * written: the revalidate time its sites run with always, and the sites
 * themselves when the gate can be asked later in this process (every Drush 8
 * binds the typed psr/log).
 */
function _provision_lock_stock_sites_before_write($root) {
  if (_provision_lock_tree_detyped($root)) {
    _provision_lock_stock_freq($root);
    if (_provision_drush8_psr_log_typed()) {
      _provision_lock_stock_sites($root);
    }
  }
}

/**
 * Why a de-typed tree is not given its stock files back yet, or '' when it
 * can be now.
 *
 * The rule: the tree is converted only when no served site can still have
 * its de-typed files in any PHP-FPM opcache on the box. Converting rewrites
 * the psr/log package and the four core logger files, which every site of
 * the platform loads from the tree once the settings.php block steps aside;
 * a stale de-typed file served beside a fresh typed one kills every request
 * that creates a logger, on every site of the platform, until opcache checks
 * the stale one again.
 *
 * A site loads those files from the tree only while its settings.php has no
 * block, or while the block has nothing to load (no stock copies of this
 * core, no pristine psr/log). So the last moment a served site can have
 * loaded them is no later than the newest of:
 * - the mtime of each served site's settings.php that has the block now (a
 *   Verify writes it; the old file runs on for up to 60 s, see
 *   _provision_lock_stock_settle());
 * - the mtime of the stock copies and of vendor/psr itself (copies built, a
 *   pristine package put back beside the package);
 * - the mtime of sites/ itself: Install, Clone, Delete, Migrate and a rename
 *   add or remove a directory there, and a site that left the platform is
 *   no longer listed;
 * - the mtime of each disabled site's vhost: from the Disable that writes it
 *   on, the site runs no PHP (see _provision_lock_stock_disabled()), so its
 *   settings.php is not judged; an Enable makes it a served site again.
 * The tree is converted only when the pristine psr/log and the stock copies
 * of this core are in place, every served site's settings.php, as this
 * process first saw it, carries the block, and that newest moment is longer
 * ago than _provision_lock_stock_settle() allows for the longest
 * opcache.revalidate_freq the platform's requests can run with.
 *
 * Missing or stale copies are built by the lock of a deferred tree, and the
 * tree then waits out the settle time after them. When no lock would build
 * them (one already failed for this very tree, or the core logger files are
 * not all de-typed; see _provision_core_logger_stock_due()), there is nothing
 * to wait for: '' sends the tree through the lock body, which names the
 * cause and notes the tree refused.
 *
 * A tree that is not in the de-typed form the block reads (one already half
 * stock) has nothing to protect: its sites load its files from the tree
 * either way, and it is converted in place.
 *
 * @return string
 *   The reason, for the task log; '' when the tree can be converted now.
 */
function _provision_lock_stock_defer($root) {
  if (!_provision_lock_tree_detyped($root)) {
    return '';
  }
  $log = _provision_psr_log_dir($root);
  $psr = dirname($log);
  $orig = $psr . '/._orig_log';
  if (_provision_psr_log_detyped($orig) !== FALSE) {
    return dt('no pristine psr/log at @orig to swap in; the platform\'s Unlock task puts the genuine package back in place (with composer when no copy is left), and the Lock after it keeps it', array('@orig' => $orig));
  }
  $snap = _provision_lock_stock_sites($root);
  $settle = _provision_lock_stock_settle($snap['freq']);
  $freq = ($snap['freq_from'] === '') ? '' : dt(' (opcache.revalidate_freq @n, set in @file)', array('@file' => $snap['freq_from'], '@n' => $snap['freq']));
  $stock = _provision_core_logger_stock_dir($root);
  if (!_provision_core_logger_stock_ok($root)) {
    if (!_provision_core_logger_stock_due($root)) {
      return '';
    }
    return dt('no stock copies of this core\'s logger files at @dir yet; the lock builds them, and the tree is converted at a task @settle s after that@freq', array('@dir' => $stock, '@settle' => $settle, '@freq' => $freq));
  }
  clearstatcache();
  $marks = array(
    'the stock copies' => (int) @filemtime($stock . '/VERSION'),
    $psr => (int) @filemtime($psr),
    $root . '/sites' => (int) @filemtime($root . '/sites'),
  );
  $vhostd = _provision_lock_stock_vhostd();
  $bare = array();
  $served = 0;
  foreach ($snap['sites'] as $sub => $site) {
    $disabled = _provision_lock_stock_disabled($vhostd, $sub);
    if ($disabled > 0) {
      $marks['the vhost of the disabled site ' . $sub] = $disabled;
      continue;
    }
    $served++;
    if (!$site['block']) {
      $bare[] = $sub;
    }
    else {
      $marks['sites/' . $sub . '/settings.php'] = $site['mtime'];
    }
  }
  if (!empty($bare)) {
    return dt('the settings.php of @n of @all served sites lacks the block that serves the stock copies (sites/@site); a Verify of that site writes it, and the tree is converted at a task @settle s after the last such change@freq', array('@n' => count($bare), '@all' => $served, '@site' => $bare[0], '@settle' => $settle, '@freq' => $freq));
  }
  $newest = 0;
  $what = '';
  foreach ($marks as $mark => $mtime) {
    if ($mtime > $newest) {
      $newest = $mtime;
      $what = $mark;
    }
  }
  $age = time() - $newest;
  if ($age < $settle) {
    return dt('@what changed @age s ago, and a site may still have de-typed files it loaded from the tree in PHP-FPM\'s opcache; the tree is converted at a task @settle s after that@freq', array('@what' => $what, '@age' => max(0, $age), '@settle' => $settle, '@freq' => $freq));
  }
  return '';
}

/**
 * What identifies the tree a lock could not give back its stock files: the
 * core logger files, the psr/log interface on disk and the pristine copy's.
 */
function _provision_lock_stock_tree_mark($root) {
  $log = _provision_psr_log_dir($root);
  return _provision_core_logger_tree_mark($root)
    . ' ' . @md5_file($log . '/src/LoggerInterface.php')
    . ' ' . @md5_file(dirname($log) . '/._orig_log/src/LoggerInterface.php');
}

/**
 * Whether a psr/log package directory carries the de-typed Aegir overlay.
 *
 * Read from the interface itself, never from a marker file: the overlay is
 * Drush 8's psr/log v1 copied over src/, whose log() takes an untyped
 * $message, while the psr/log v2/v3 a Drupal 10+ codebase ships declares
 * string|\Stringable and ': void'. The old test looked for the overlay's
 * Test/TestLogger.php instead, a file the copy may not deliver and any
 * tests-stripping pass removes, and both the lock and the unlock then read
 * the wrong state and skipped the package, silently.
 *
 * @return bool|null
 *   TRUE = de-typed (overlay in place), FALSE = typed (genuine package),
 *   NULL = no readable interface file.
 */
function _provision_psr_log_detyped($log_dir) {
  $file = $log_dir . '/src/LoggerInterface.php';
  if (!is_file($file) || !is_readable($file)) {
    return NULL;
  }
  $content = file_get_contents($file);
  if ($content === FALSE || strpos($content, 'function log(') === FALSE) {
    return NULL;
  }
  return (strpos($content, 'Stringable') === FALSE);
}

/**
 * Put the genuine psr/log back into a Drupal 10+ codebase, in place.
 *
 * Every step is judged by content and written to the task log. The pristine
 * copy the lock keeps at vendor/psr/._orig_log is copied file by file over
 * the overlaid src/, never renamed: the former restore moved the whole
 * package directory to a stash and moved the copy back, and when the first
 * move failed (a stash parent that was not there, a vendor/psr the backend
 * user cannot write) the second one buried the pristine copy INSIDE the
 * de-typed directory, every later unlock skipped the package, and the
 * site-local Drush died on Consolidation\Log\Logger::log() at every install
 * with nothing in the task log (omega8cc/boa#1943). A copy buried that way
 * is recognised and used. With no usable pristine copy composer reinstalls
 * the package. Whatever the route, the interface is read again afterwards:
 * a codebase still de-typed is reported and the caller must not run the
 * site-local Drush against it. The account's Drush 8 template plays no part
 * here, so the restore runs on every unlock.
 *
 * @return bool
 *   TRUE when the codebase carries the genuine psr/log now.
 */
function _provision_psr_log_restore($root) {
  $log = _provision_psr_log_dir($root);
  if ($log === '') {
    return TRUE;
  }
  $who = provision_current_user();
  $state = _provision_psr_log_detyped($log);
  if ($state === FALSE) {
    drush_log(dt('PSR/LOG genuine psr/log already in place in @dir', array('@dir' => $log)), 'info');
    return TRUE;
  }
  if ($state === NULL) {
    // No readable interface (an interrupted copy, a missing file): cannot
    // tell, so put the genuine package back; the read-back below decides.
    drush_log(dt('PSR/LOG cannot read @file to tell the Aegir overlay from the genuine psr/log; restoring the genuine package anyway', array('@file' => $log . '/src/LoggerInterface.php')), 'advisory');
  }
  $orig = dirname($log) . '/._orig_log';
  $nested = $log . '/._orig_log';
  $source = '';
  if (is_dir($orig) && _provision_psr_log_detyped($orig) === FALSE) {
    $source = $orig;
  }
  elseif (is_dir($nested) && _provision_psr_log_detyped($nested) === FALSE) {
    // Buried inside the package by an earlier unlock whose stash move failed.
    // Back beside the package when its parent lets the backend write (a
    // stale copy already there gives way); used where it is otherwise, and
    // left there as the only pristine copy.
    if (is_dir($orig)) {
      _provision_recursive_delete($orig);
    }
    if (!is_dir($orig) && drush_shell_exec('mv -f %s %s', $nested, $orig) && is_dir($orig)) {
      drush_log(dt('PSR/LOG the pristine copy was buried at @nested by an earlier unlock; moved back to @orig', array('@nested' => $nested, '@orig' => $orig)), 'advisory');
      $source = $orig;
    }
    else {
      drush_log(dt('PSR/LOG the pristine copy was buried at @nested by an earlier unlock and could not be moved back beside the package (is @parent writable by @user?); using it from there', array('@nested' => $nested, '@parent' => dirname($log), '@user' => $who)), 'advisory');
      $source = $nested;
    }
  }
  if ($source !== '') {
    drush_shell_exec('cp -af %s/. %s/', $source, $log);
    if (is_dir($log . '/src/Test')) {
      _provision_recursive_delete($log . '/src/Test');
    }
    if (_provision_psr_log_detyped($log) === FALSE) {
      drush_log(dt('PSR/LOG genuine psr/log restored in @dir from @src', array('@dir' => $log, '@src' => $source)), 'success');
      return TRUE;
    }
    drush_log(dt('PSR/LOG copying @src over @dir left it de-typed; reinstalling the package with composer', array('@src' => $source, '@dir' => $log)), 'warning');
  }
  else {
    drush_log(dt('PSR/LOG no pristine copy at @orig; reinstalling the package with composer', array('@orig' => $orig)), 'advisory');
  }
  $approot = findAppRoot($root);
  $output = '';
  if (!empty($approot) && is_file($approot . '/composer.json')) {
    drush_shell_cd_and_exec($approot, 'composer reinstall psr/log --no-interaction --no-progress');
    $output = trim(implode("\n", drush_shell_exec_output()));
  }
  drush_log(dt('PSR/LOG composer reinstall psr/log in @root: @out', array(
    '@root' => empty($approot) ? $root : $approot,
    '@out' => ($output === '') ? 'no output (composer not found for ' . $who . ', or no composer.json)' : $output,
  )), 'notice');
  if (_provision_psr_log_detyped($log) === FALSE) {
    drush_log(dt('PSR/LOG genuine psr/log reinstalled in @dir by composer', array('@dir' => $log)), 'success');
    return TRUE;
  }
  drush_log(dt('PSR/LOG @dir still carries the de-typed Aegir psr/log overlay (or no readable LoggerInterface.php), so no site-local Drush can start against it (Consolidation\Log\Logger::log() does not match the untyped Psr\Log\LoggerInterface::log()). Pristine copy at @orig: @orig_state. Make @parent writable by @user, or run "composer reinstall psr/log" in @root as @user, then run Verify + Lock Drush on the platform and retry.', array(
    '@dir' => $log,
    '@orig' => $orig,
    '@orig_state' => is_dir($orig) ? (_provision_psr_log_detyped($orig) === FALSE ? 'present' : 'present but de-typed') : 'absent',
    '@parent' => dirname($log),
    '@user' => $who,
    '@root' => empty($approot) ? $root : $approot,
  )), 'warning');
  return FALSE;
}

/**
 * Lay the Aegir psr/log overlay over a Drupal 10+ codebase, in place.
 *
 * The pristine package stays beside it at vendor/psr/._orig_log for the
 * unlock. It is taken from the codebase only while the codebase carries the
 * genuine (typed) package, and refreshed then whenever it is missing, not
 * itself genuine, or a different package version (a tenant's composer
 * update moves psr/log on between locks); a fresh copy is written beside
 * the old one and swapped in only once it reads genuine, so a parent the
 * backend cannot write never costs the copy it already has. The overlay is
 * judged by content, the same way the unlock judges it, and read back;
 * nothing here renames the package directory.
 *
 * @return bool
 *   TRUE when the codebase carries the overlay now.
 */
function _provision_psr_log_overlay($root, $psr_tpl) {
  $log = _provision_psr_log_dir($root);
  if ($log === '') {
    return TRUE;
  }
  $who = provision_current_user();
  $state = _provision_psr_log_detyped($log);
  $orig = dirname($log) . '/._orig_log';
  $nested = $log . '/._orig_log';
  // A pristine copy buried inside the package by an earlier unlock goes back
  // beside it when the parent allows; a second copy is removed.
  if (is_dir($nested)) {
    if (!is_dir($orig)) {
      drush_shell_exec('mv -f %s %s', $nested, $orig);
    }
    if (is_dir($nested) && is_dir($orig) && _provision_psr_log_detyped($orig) === FALSE) {
      _provision_recursive_delete($nested);
    }
  }
  if ($state === TRUE) {
    drush_log(dt('PSR/LOG Aegir overlay already in place in @dir', array('@dir' => $log)), 'info');
    return TRUE;
  }
  if (!is_dir($psr_tpl)) {
    drush_log(dt('PSR/LOG the Drush 8 psr/log template @tpl is missing, so the Aegir overlay cannot be laid over @dir; the account\'s Drush 8 copy is incomplete (an octopus up-* pass reinstalls it), then run Verify again', array('@tpl' => $psr_tpl, '@dir' => $log)), 'warning');
    return FALSE;
  }
  if ($state === FALSE) {
    $refresh = !is_dir($orig) || _provision_psr_log_detyped($orig) !== FALSE
      || @md5_file($orig . '/composer.json') !== @md5_file($log . '/composer.json');
    if ($refresh) {
      $fresh = $orig . '.new';
      if (is_dir($fresh)) {
        _provision_recursive_delete($fresh);
      }
      drush_shell_exec('cp -a %s %s', $log, $fresh);
      if (is_dir($fresh . '/._orig_log')) {
        _provision_recursive_delete($fresh . '/._orig_log');
      }
      $swapped = FALSE;
      if (is_dir($fresh) && _provision_psr_log_detyped($fresh) === FALSE) {
        if (is_dir($orig)) {
          _provision_recursive_delete($orig);
        }
        $swapped = !is_dir($orig) && drush_shell_exec('mv -f %s %s', $fresh, $orig) && is_dir($orig);
      }
      if (is_dir($fresh)) {
        _provision_recursive_delete($fresh);
      }
      if (!$swapped) {
        // A copy that still reads genuine, beside the package or buried
        // inside it, serves the next unlock; only its absence is a warning.
        if (is_dir($orig) && _provision_psr_log_detyped($orig) === FALSE) {
          $kept = 'keeping the copy already there';
        }
        elseif (is_dir($nested) && _provision_psr_log_detyped($nested) === FALSE) {
          $kept = 'keeping the copy inside the package';
        }
        else {
          $kept = '';
        }
        drush_log(dt('PSR/LOG could not keep a fresh pristine copy of @dir at @orig (is @parent writable by @user?); @kept', array('@dir' => $log, '@orig' => $orig, '@parent' => dirname($log), '@user' => $who, '@kept' => ($kept === '') ? 'the next unlock will reinstall the package with composer' : $kept)), ($kept === '') ? 'warning' : 'advisory');
      }
    }
  }
  else {
    // No readable interface: copying the overlay in is the repair; no copy
    // is taken from a tree that cannot be read.
    drush_log(dt('PSR/LOG cannot read @file to tell the Aegir overlay from the genuine psr/log; applying the overlay anyway', array('@file' => $log . '/src/LoggerInterface.php')), 'advisory');
  }
  drush_shell_exec('cp -af %s/. %s/src/', $psr_tpl, $log);
  if (_provision_psr_log_detyped($log) === TRUE) {
    drush_log(dt('PSR/LOG Aegir overlay applied in @dir (pristine copy at @orig)', array('@dir' => $log, '@orig' => $orig)), 'success');
    return TRUE;
  }
  drush_log(dt('PSR/LOG the overlay copy from @tpl into @dir did not take (is @src writable by @user?); Aegir Drush 8 cannot bootstrap this codebase', array('@tpl' => $psr_tpl, '@dir' => $log, '@src' => $log . '/src', '@user' => $who)), 'warning');
  return FALSE;
}

/**
 * The four core logger files the lock's core patch de-types, relative to the
 * docroot. The same four in Drupal 10 and 11.
 */
function _provision_core_logger_files() {
  return array(
    'core/lib/Drupal/Core/Logger/RfcLoggerTrait.php',
    'core/lib/Drupal/Core/Logger/LoggerChannel.php',
    'core/modules/dblog/src/Logger/DbLog.php',
    'core/modules/syslog/src/Logger/SysLog.php',
  );
}

/**
 * Where the lock keeps the stock copies of those files: beside the pristine
 * psr/log package. '' when the codebase has no psr/log.
 */
function _provision_core_logger_stock_dir($root) {
  $log = _provision_psr_log_dir($root);
  return ($log === '') ? '' : dirname($log) . '/._orig_core';
}

/**
 * Whether a core logger file declares log() the stock way.
 *
 * Read from the declaration itself, as the psr/log state is.
 *
 * @return bool|null
 *   TRUE = stock (typed message), FALSE = de-typed by the lock's patch,
 *   NULL = unreadable, or a declaration this does not know.
 */
function _provision_core_logger_typed($file) {
  if (!is_file($file) || !is_readable($file)) {
    return NULL;
  }
  $content = file_get_contents($file);
  if ($content === FALSE) {
    return NULL;
  }
  if (preg_match('/function log\(\$level,\s*[^$)]*Stringable[^$)]*\$message/', $content)) {
    return TRUE;
  }
  if (preg_match('/function log\(\$level,\s*\$message/', $content)) {
    return FALSE;
  }
  return NULL;
}

/**
 * Whether the stock copies are complete and taken from this core.
 */
function _provision_core_logger_stock_ok($root) {
  $dir = _provision_core_logger_stock_dir($root);
  if ($dir === '' || !is_dir($dir)) {
    return FALSE;
  }
  foreach (_provision_core_logger_files() as $rel) {
    if (_provision_core_logger_typed($dir . '/' . $rel) !== TRUE) {
      return FALSE;
    }
  }
  $mark = @file_get_contents($dir . '/VERSION');
  return is_string($mark) && trim($mark) === (string) drush_drupal_version();
}

/**
 * Whether settings.php has everything it loads the stock classes from: the
 * copies of the core logger files and a pristine psr/log that reads typed.
 */
function _provision_core_logger_web_ready($root) {
  $dir = _provision_core_logger_stock_dir($root);
  return $dir !== '' && _provision_core_logger_stock_ok($root)
    && _provision_psr_log_detyped(dirname($dir) . '/._orig_log') === FALSE;
}

/**
 * Whether a locked tree still owes the web its stock copies and the lock body
 * can deliver them.
 *
 * Only then is the tree 'partial'. One whose pristine psr/log is missing or
 * de-typed (the lock cannot take that copy from an overlaid package), or
 * whose four core logger files do not all read de-typed (one of them
 * missing, or in a form the reader does not know), would be sent through
 * the lock body by every Verify without ever getting there.
 */
function _provision_core_logger_stock_due($root) {
  $dir = _provision_core_logger_stock_dir($root);
  if ($dir === '' || _provision_core_logger_stock_ok($root)) {
    return FALSE;
  }
  if (_provision_psr_log_detyped(dirname($dir) . '/._orig_log') !== FALSE) {
    return FALSE;
  }
  foreach (_provision_core_logger_files() as $rel) {
    if (_provision_core_logger_typed($root . '/' . $rel) !== FALSE) {
      return FALSE;
    }
  }
  // A build that already failed for this very tree (the patch does not
  // reverse on files edited by hand or patched by another template) is not
  // tried again by every Verify. Any real lock run still tries, and a new
  // core or a changed file is a new tree.
  $tried = @file_get_contents($dir . '.failed');
  if (is_string($tried) && trim($tried) === _provision_core_logger_tree_mark($root)) {
    return FALSE;
  }
  return TRUE;
}

/**
 * What identifies the tree a stock-copy build was tried on: the core version
 * and the four core logger files as they are on disk.
 */
function _provision_core_logger_tree_mark($root) {
  $mark = (string) drush_drupal_version();
  foreach (_provision_core_logger_files() as $rel) {
    $mark .= ' ' . @md5_file($root . '/' . $rel);
  }
  return $mark;
}

/**
 * A stock-copy build failed on a de-typed tree: note which tree (see
 * _provision_core_logger_stock_due()), drop the half-built copies.
 *
 * @return bool
 *   Always FALSE, for the caller to return.
 */
function _provision_core_logger_stock_failed($root, $new) {
  $dir = _provision_core_logger_stock_dir($root);
  if (is_dir($new)) {
    _provision_recursive_delete($new);
  }
  if ($dir !== '') {
    @file_put_contents($dir . '.failed', _provision_core_logger_tree_mark($root) . "\n");
  }
  return FALSE;
}

/**
 * Keep stock copies of the core logger files for whatever is not Drush 8.
 *
 * The locked state exists for Aegir's own Drush: it brings psr/log v1, so the
 * codebase's psr/log and core's logger classes are de-typed on disk. A web
 * request has no such need, and with those files de-typed every logger
 * written for the typed psr/log (a contributed module's own logger, a
 * subclass of a core logger) died at class load on a locked platform. The
 * settings.php of each site therefore loads the stock classes from the
 * copies kept here and from the pristine psr/log beside them, before
 * anything else has loaded one; a process that already has (Drush 8 binds
 * its psr/log at preflight) is left to the files on disk.
 *
 * The copies are taken from the tree as it is: plainly while it is still
 * stock, and through the lock's own core patch, reversed on the copies, when
 * an earlier lock already de-typed it. They are built beside the old ones
 * and swapped in only when all four read stock, and they carry the core
 * version they belong to: settings.php ignores copies of another core.
 * Failure costs nothing but the old behaviour, so it is logged, not fatal.
 *
 * @return bool
 *   TRUE when the stock copies are in place for this core.
 */
function _provision_core_logger_stock_keep($root, $patch_tpl) {
  $dir = _provision_core_logger_stock_dir($root);
  if ($dir === '') {
    return FALSE;
  }
  $who = provision_current_user();
  $files = _provision_core_logger_files();
  $typed = 0;
  $detyped = 0;
  foreach ($files as $rel) {
    $state = _provision_core_logger_typed($root . '/' . $rel);
    if ($state === TRUE) {
      $typed++;
    }
    elseif ($state === FALSE) {
      $detyped++;
    }
  }
  if ($typed !== count($files) && $detyped !== count($files)) {
    drush_log(dt('CORE/STOCK the core logger files in @root are neither all stock nor all de-typed (@typed stock, @detyped de-typed of @all), so no stock copies are kept for the web', array('@root' => $root, '@typed' => $typed, '@detyped' => $detyped, '@all' => count($files))), 'advisory');
    return FALSE;
  }
  $new = $dir . '.new';
  if (is_dir($new)) {
    _provision_recursive_delete($new);
  }
  foreach ($files as $rel) {
    drush_shell_exec('mkdir -p %s', dirname($new . '/' . $rel));
    drush_shell_exec('cp -f %s %s', $root . '/' . $rel, $new . '/' . $rel);
    if (!is_file($new . '/' . $rel)) {
      drush_log(dt('CORE/STOCK could not copy @file to @new (is @parent writable by @user?), so no stock copies are kept for the web', array('@file' => $rel, '@new' => $new, '@parent' => dirname($dir), '@user' => $who)), 'advisory');
      return _provision_core_logger_stock_failed($root, $new);
    }
  }
  if ($detyped === count($files)) {
    if (!is_file($patch_tpl)) {
      drush_log(dt('CORE/STOCK the core patch @tpl is missing, so the de-typed core logger files of @root cannot be turned back into stock copies for the web', array('@tpl' => $patch_tpl, '@root' => $root)), 'advisory');
      return _provision_core_logger_stock_failed($root, $new);
    }
    if (!drush_shell_exec('patch --dry-run -R -d %s -p1 < %s', $new, $patch_tpl)) {
      drush_log(dt('CORE/STOCK the core patch @tpl does not reverse cleanly on copies of the de-typed core logger files of @root (edited by hand, or patched by another template), so no stock copies are kept for the web', array('@tpl' => $patch_tpl, '@root' => $root)), 'advisory');
      return _provision_core_logger_stock_failed($root, $new);
    }
    drush_shell_exec('patch --no-backup-if-mismatch -R -d %s -p1 < %s', $new, $patch_tpl);
  }
  foreach ($files as $rel) {
    if (_provision_core_logger_typed($new . '/' . $rel) !== TRUE) {
      drush_log(dt('CORE/STOCK the copy of @file does not read stock, so no stock copies are kept for the web', array('@file' => $rel)), 'advisory');
      return _provision_core_logger_stock_failed($root, $new);
    }
  }
  file_put_contents($new . '/VERSION', drush_drupal_version() . "\n");
  drush_shell_exec('chmod -R u=rwX,go=rX %s', $new);
  if (is_dir($dir)) {
    _provision_recursive_delete($dir);
  }
  if (is_dir($dir) || !drush_shell_exec('mv -f %s %s', $new, $dir) || !_provision_core_logger_stock_ok($root)) {
    drush_log(dt('CORE/STOCK could not put the stock copies of the core logger files at @dir (is @parent writable by @user?)', array('@dir' => $dir, '@parent' => dirname($dir), '@user' => $who)), 'advisory');
    return _provision_core_logger_stock_failed($root, $new);
  }
  if (is_file($dir . '.failed')) {
    @unlink($dir . '.failed');
  }
  drush_log(dt('CORE/STOCK stock copies of the core logger files kept at @dir for core @version', array('@dir' => $dir, '@version' => drush_drupal_version())), 'success');
  return TRUE;
}

/**
 * Remove the stock copies: the tree itself is stock again.
 */
function _provision_core_logger_stock_drop($root) {
  $dir = _provision_core_logger_stock_dir($root);
  if ($dir === '') {
    return;
  }
  foreach (array($dir, $dir . '.new') as $gone) {
    if (is_dir($gone)) {
      _provision_recursive_delete($gone);
      drush_log(dt('CORE/STOCK removed @dir', array('@dir' => $gone)), 'info');
    }
  }
  foreach (array($dir . '.failed', $dir . '.freq') as $note) {
    if (is_file($note)) {
      @unlink($note);
    }
  }
}

/**
 * The core patch template cut into one patch per core logger file.
 *
 * @return array
 *   The relative path of each of _provision_core_logger_files() the
 *   template changes => its own section of the template, from its "--- a/"
 *   line to the next file. Empty when the template cannot be read.
 */
function _provision_core_patch_sections($patch_tpl) {
  $text = @file_get_contents($patch_tpl);
  if (!is_string($text) || $text === '') {
    return array();
  }
  $known = _provision_core_logger_files();
  $sections = array();
  $current = NULL;
  foreach (preg_split('/(?<=\n)/', $text) as $line) {
    if (strncmp($line, 'diff ', 5) === 0) {
      $current = NULL;
      continue;
    }
    if (strncmp($line, '--- a/', 6) === 0) {
      $path = preg_replace('/\s.*$/s', '', substr($line, 6));
      $current = in_array($path, $known, TRUE) ? $path : NULL;
      if ($current !== NULL) {
        $sections[$current] = '';
      }
    }
    if ($current !== NULL) {
      $sections[$current] .= $line;
    }
  }
  foreach ($sections as $rel => $section) {
    if (strpos($section, "\n@@ ") === FALSE) {
      unset($sections[$rel]);
    }
  }
  return $sections;
}

/**
 * Put the core patch on the core logger files, or take it off, file by file.
 *
 * A tree can carry the patch on some of the four files only: a platform
 * built from a tarball that an older three-file patch had already de-typed,
 * or one an older template patched in part. Run whole over such a tree, the
 * patch fails its dry run both ways (a hunk already applied fails it as
 * surely as one not applied yet), so the lock could not finish the tree and
 * the unlock could not take it back. The template is therefore cut into one
 * patch per file and only the files that read the other way are touched:
 * those that read stock on the lock, those that read de-typed on the
 * unlock. A file that reads neither way (missing, or in a form the reader
 * does not know) is left as it is. Every file to change must pass its own
 * dry run before any of them is changed, so a refusal leaves the tree as it
 * found it.
 *
 * @param string $root
 *   The docroot.
 * @param string $patch_tpl
 *   The core patch template.
 * @param bool $reverse
 *   TRUE to take the patch off (the unlock).
 * @param bool $check_only
 *   TRUE to run the dry runs only: nothing is changed and no error is set.
 * @param array $skip
 *   Files (relative to the docroot) to leave as they are.
 *
 * @return bool
 *   TRUE when every file that needed it was changed (or, checking only,
 *   would be), or none needed it; FALSE when a dry run failed or the
 *   template carries no change for a file that needs one, with the error
 *   set unless only checking.
 */
function _provision_core_patch_files($root, $patch_tpl, $reverse, $check_only = FALSE, $skip = array()) {
  $todo = array();
  foreach (_provision_core_logger_files() as $rel) {
    if (in_array($rel, $skip, TRUE)) {
      continue;
    }
    if (_provision_core_logger_typed($root . '/' . $rel) === !$reverse) {
      $todo[] = $rel;
    }
  }
  if (empty($todo)) {
    return TRUE;
  }
  $error = $reverse ? 'PROVISION_CORE_PATCH_REVERT_DRYRUN_FAILED' : 'PROVISION_CORE_PATCH_DRYRUN_FAILED';
  $sections = _provision_core_patch_sections($patch_tpl);
  $parts = array();
  $refused = array();
  foreach ($todo as $rel) {
    if (!isset($sections[$rel])) {
      $refused[] = $rel;
      continue;
    }
    $part = drush_tempnam('provision_core_patch_');
    if (!is_file($part) || file_put_contents($part, $sections[$rel]) === FALSE) {
      $refused[] = $rel;
      continue;
    }
    $parts[$rel] = $part;
  }
  // -N: a change the reader did not see is refused by the dry run, never
  // applied twice or turned around.
  $flags = $reverse ? '-R -N' : '-N';
  foreach ($parts as $rel => $part) {
    if (!drush_shell_exec('patch --dry-run ' . $flags . ' -d %s -p1 < %s', $root, $part)) {
      $refused[] = $rel;
    }
  }
  if (!empty($refused) || $check_only) {
    foreach ($parts as $part) {
      @unlink($part);
    }
    if ($check_only) {
      return empty($refused);
    }
    if ($reverse) {
      return drush_set_error($error, dt('Core patch would not revert cleanly in @webRoot (@files); skipping to avoid a partial revert.', array('@webRoot' => $root, '@files' => implode(', ', $refused))));
    }
    return drush_set_error($error, dt('Core patch would not apply cleanly in @webRoot (@files); skipping to avoid a partial patch.', array('@webRoot' => $root, '@files' => implode(', ', $refused))));
  }
  // A hunk that lands at an offset (an older core than the template was
  // made from) would otherwise leave a .orig copy beside the core file.
  foreach ($parts as $rel => $part) {
    drush_log(dt('CORE/PATCH/@what @patchCoreTpl for @file in @webRoot', array('@what' => $reverse ? 'REVERT' : 'APPLY', '@patchCoreTpl' => $patch_tpl, '@file' => $rel, '@webRoot' => $root)), 'info');
    $success = drush_shell_exec('patch --no-backup-if-mismatch ' . $flags . ' -d %s -p1 < %s', $root, $part);
    $result = drush_shell_exec_output();
    foreach ($result as $index => $line) {
      if (!$success) { // Log the entire error as a warning.
        $line_status = 'warning';
      }
      else { // Only log the last line as success.
        $line_status = $index+1 == count($result) ? 'success' : 'notice';
      }
      drush_log($line, $line_status);
    }
    @unlink($part);
  }
  return TRUE;
}

/**
 * Every regular file under a path: the path itself when it is a file. Links
 * are not followed.
 */
function _provision_lock_stock_files($path) {
  if (is_link($path)) {
    return array();
  }
  if (is_file($path)) {
    return array($path);
  }
  $files = array();
  if (is_dir($path)) {
    $walk = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($path, FilesystemIterator::SKIP_DOTS));
    foreach ($walk as $file) {
      if (!$file->isLink() && $file->isFile()) {
        $files[] = $file->getPathname();
      }
    }
  }
  sort($files);
  return $files;
}

/**
 * Give everything about to be renamed into place an mtime the files it
 * replaces never had.
 *
 * PHP-FPM's opcache tells a file from the one it compiled by mtime alone, in
 * whole seconds. A file renamed into place with its predecessor's mtime is
 * never compiled again: the stock copy of RfcLoggerTrait.php is taken in the
 * same second the core patch de-types the tree, so the stock trait renamed in
 * with the copy's mtime left opcache serving the de-typed one beside stock
 * DbLog and SysLog until PHP-FPM restarted. The files being replaced are
 * touched first (no compile is kept while a file is younger than
 * opcache.file_update_protection, so one compiled in the instant between the
 * two renames is not kept either); then every new file is stamped one second
 * past now and past every file it replaces.
 *
 * @param array $pairs
 *   Target path => the new file or directory that replaces it.
 *
 * @return bool
 *   FALSE when a new file did not take the stamp.
 */
function _provision_lock_stock_stamp($pairs) {
  $old = array();
  $new = array();
  foreach ($pairs as $target => $fresh) {
    $old = array_merge($old, _provision_lock_stock_files($target));
    $new = array_merge($new, _provision_lock_stock_files($fresh));
  }
  if (empty($new)) {
    return FALSE;
  }
  foreach ($old as $file) {
    @touch($file);
  }
  clearstatcache();
  $stamp = time();
  foreach ($old as $file) {
    $mtime = @filemtime($file);
    if ($mtime !== FALSE && $mtime > $stamp) {
      $stamp = $mtime;
    }
  }
  $stamp++;
  foreach ($new as $file) {
    if (!@touch($file, $stamp)) {
      return FALSE;
    }
  }
  clearstatcache();
  foreach ($new as $file) {
    if (@filemtime($file) !== $stamp) {
      return FALSE;
    }
  }
  return TRUE;
}

/**
 * Give a de-typed locked tree its genuine psr/log and stock core logger
 * files back by rename.
 *
 * While a tree reads de-typed, the block in each site's settings.php serves
 * the web from the stock copies, and it steps aside the moment either the
 * psr/log interface or RfcLoggerTrait.php on disk reads typed. Changed one
 * after the other in place, the files left a moment in which the web read a
 * typed psr/log beside de-typed core, and PHP-FPM's opcache kept what it
 * compiled then for up to a minute: every site of the platform answered 500
 * for that minute. So the three core files the block does not read are
 * reverted first, the genuine package and the stock RfcLoggerTrait.php are
 * built beside their targets, stamped (see _provision_lock_stock_stamp()),
 * and renamed into place one right after the other. That is clean only for a
 * tree no site has loaded those files from lately, which the caller makes
 * sure of (see _provision_lock_stock_defer()).
 *
 * @return bool
 *   TRUE when the tree reads stock now; FALSE when it is not a de-typed tree
 *   with a pristine psr/log and stock copies of this core, or a step failed,
 *   with the tree left or put back de-typed.
 */
function _provision_lock_stock_swap($root, $patch_tpl) {
  $log = _provision_psr_log_dir($root);
  $psr = dirname($log);
  $trait_rel = 'core/lib/Drupal/Core/Logger/RfcLoggerTrait.php';
  $trait = $root . '/' . $trait_rel;
  if (!_provision_lock_tree_detyped($root)
    || _provision_psr_log_detyped($psr . '/._orig_log') !== FALSE
    || !_provision_core_logger_stock_ok($root)) {
    drush_log(dt('PSR/LOG @root is not a de-typed tree with a pristine psr/log and stock copies of this core beside it, so nothing is swapped into place', array('@root' => $root)), 'advisory');
    return FALSE;
  }
  $new_log = $psr . '/.log.new';
  $old_log = $psr . '/.log.old';
  $new_trait = $trait . '.new';
  foreach (array($new_log, $old_log) as $gone) {
    if (is_dir($gone)) {
      _provision_recursive_delete($gone);
    }
  }
  @unlink($new_trait);
  drush_shell_exec('cp -a %s %s', $psr . '/._orig_log', $new_log);
  foreach (array($new_log . '/src/Test', $new_log . '/._orig_log') as $gone) {
    if (is_dir($gone)) {
      _provision_recursive_delete($gone);
    }
  }
  drush_shell_exec('cp %s %s', _provision_core_logger_stock_dir($root) . '/' . $trait_rel, $new_trait);
  if (is_file($new_trait)) {
    @chmod($new_trait, fileperms($trait) & 0777);
  }
  if (_provision_psr_log_detyped($new_log) !== FALSE || _provision_core_logger_typed($new_trait) !== TRUE) {
    drush_log(dt('PSR/LOG could not build the genuine psr/log at @new and the stock @file beside their targets in @root (is @psr writable by @user?)', array('@new' => $new_log, '@file' => $trait_rel, '@root' => $root, '@psr' => $psr, '@user' => provision_current_user())), 'advisory');
    if (is_dir($new_log)) {
      _provision_recursive_delete($new_log);
    }
    @unlink($new_trait);
    return FALSE;
  }
  // The block still serves the web from the copies while these three
  // change. A refused dry run changes none of them (and sets the error).
  if (!_provision_core_patch_files($root, $patch_tpl, TRUE, FALSE, array($trait_rel))) {
    _provision_recursive_delete($new_log);
    @unlink($new_trait);
    return FALSE;
  }
  if (!_provision_lock_stock_stamp(array($log => $new_log, $trait => $new_trait))) {
    drush_log(dt('PSR/LOG could not give the genuine psr/log at @new and the stock @file a new mtime in @root; the tree stays de-typed', array('@new' => $new_log, '@file' => $trait_rel, '@root' => $root)), 'advisory');
    _provision_core_patch_files($root, $patch_tpl, FALSE, FALSE, array($trait_rel));
    _provision_recursive_delete($new_log);
    @unlink($new_trait);
    return FALSE;
  }
  $swapped = FALSE;
  if (@rename($log, $old_log)) {
    if (!@rename($new_log, $log)) {
      @rename($old_log, $log);
    }
    elseif (!@rename($new_trait, $trait)) {
      @rename($log, $new_log);
      @rename($old_log, $log);
    }
    else {
      $swapped = TRUE;
    }
  }
  if (!$swapped) {
    // Back to the de-typed tree the block serves the web from.
    _provision_core_patch_files($root, $patch_tpl, FALSE, FALSE, array($trait_rel));
    foreach (array($new_log, $old_log) as $gone) {
      if (is_dir($gone)) {
        _provision_recursive_delete($gone);
      }
    }
    @unlink($new_trait);
    drush_log(dt('PSR/LOG could not swap the genuine psr/log and the stock @file into place in @root; the tree stays de-typed', array('@file' => $trait_rel, '@root' => $root)), 'advisory');
    return FALSE;
  }
  _provision_recursive_delete($old_log);
  drush_log(dt('PSR/LOG genuine psr/log and stock core logger files swapped into place in @root', array('@root' => $root)), 'success');
  return TRUE;
}

/**
 * Custom helper function findAppRoot
 */
function findAppRoot($startDir) {
  $dir = realpath($startDir);
  // A start that is not there has no real path, and the walk below would
  // never reach '/': it would never end.
  if ($dir === FALSE) {
    return null;
  }
  while ($dir !== '/' && !is_dir($dir . '/vendor')) {
    $dir = dirname($dir);
  }
  return is_dir($dir . '/vendor') ? $dir : null;
}

/**
 * Check codebase status for core/console patches
 */
function provision_check_codebase_status() {

  // Add platform root auto-discovery to avoid confusing
  // Composer based D8+ codebase root with Drupal real root.
  //d()->root = provision_auto_fix_platform_root(d()->root);
  d()->appRoot = findAppRoot(d()->root);

  if (is_dir(d()->appRoot)) {
    d()->symfonyDir = d()->appRoot . '/vendor/symfony/';
  }

  // Initialise patch-state flags before the symfonyDir gate so callers (the
  // idempotency predicate, the verify auto-lock guard) never read an unset
  // property on a not-yet-built or pre-D10 platform.
  d()->isCorePatched = FALSE;
  d()->isCoreStock = TRUE;
  d()->isConsolePatched = FALSE;
  d()->isValidatorPatched = FALSE;

  if (is_dir(d()->symfonyDir)) {

    drush_log(dt('CHECK/CODE/APP =@appRoot= FOR @webRoot', array('@appRoot' => d()->appRoot, '@webRoot' => d()->root)), 'info');
    drush_log(dt('CHECK/CODE/VENDOR =@symfonyDir= FOR @webRoot', array('@symfonyDir' => d()->symfonyDir, '@webRoot' => d()->root)), 'info');
    drush_log(dt('CHECK/CODE/VALIDATOR =@appRoot= FOR @webRoot', array('@appRoot' => d()->appRoot, '@webRoot' => d()->root)), 'info');

    // Each of the four core logger files the core patch de-types is read on
    // its own. The patch counts as on (isCorePatched) when none of them reads
    // stock, and as off (isCoreStock) when none reads de-typed. A tree with
    // both (an older patch de-typed some of them) is neither: the lock
    // finishes it and the unlock takes it back, file by file (see
    // _provision_core_patch_files()). A file that reads neither way (missing,
    // or in a form the reader does not know) counts for neither.
    $core_stock = 0;
    $core_detyped = 0;
    foreach (_provision_core_logger_files() as $rel) {
      $core_state = _provision_core_logger_typed(d()->root . '/' . $rel);
      if ($core_state === TRUE) {
        $core_stock++;
      }
      elseif ($core_state === FALSE) {
        $core_detyped++;
      }
    }
    d()->isCorePatched = ($core_stock === 0 && $core_detyped > 0);
    d()->isCoreStock = ($core_detyped === 0);
    drush_log(dt('CHECK/CODE/CORE =@is_core_patched= FOR @webRoot (@detyped de-typed, @stock stock of @all)', array('@is_core_patched' => d()->isCorePatched, '@webRoot' => d()->root, '@detyped' => $core_detyped, '@stock' => $core_stock, '@all' => count(_provision_core_logger_files()))), 'info');

    d()->isConsolePatched = FALSE;
    $console_file_path = d()->symfonyDir . 'console/Output/Output.php';
    if (drush_drupal_major_version() > 10) {
      $console_search_string = ': void;';
    }
    else {
      $console_search_string = 'doWrite(string';
    }
    $console_file_content = file_get_contents($console_file_path);
    if (strpos($console_file_content, $console_search_string) == false) {
      d()->isConsolePatched = TRUE;
    }
    drush_log(dt('CHECK/CODE/CONSOLE =@is_console_patched= FOR @webRoot', array('@is_console_patched' => d()->isConsolePatched, '@webRoot' => d()->root)), 'info');

    d()->isValidatorPatched = FALSE;
    $validator_file_path = d()->root . '/core/modules/package_manager/src/Validator/DiskSpaceValidator.php';
    $validator_search_string = 'assume plenty of space';
    $validator_file_content = file_get_contents($validator_file_path);
    if (strpos($validator_file_content, $validator_search_string) == true) {
      d()->isValidatorPatched = TRUE;
    }
    drush_log(dt('CHECK/CODE/VALIDATOR =@is_validator_patched= FOR @valFile', array('@is_validator_patched' => d()->isValidatorPatched, '@valFile' => $validator_file_path)), 'info');

    $psr_dir = _provision_psr_log_dir(d()->root);
    $psr_state = 'none';
    if ($psr_dir !== '') {
      $psr_detyped = _provision_psr_log_detyped($psr_dir);
      if ($psr_detyped === NULL) {
        $psr_state = 'unreadable';
      }
      elseif ($psr_detyped) {
        $psr_state = 'overlay';
      }
      else {
        $psr_state = 'typed';
      }
    }
    drush_log(dt('CHECK/CODE/PSRLOG =@state= FOR @dir', array('@state' => $psr_state, '@dir' => ($psr_dir === '') ? d()->root : $psr_dir)), 'info');
    drush_log(dt('CHECK/CODE/STOCK =@state= FOR @dir', array('@state' => _provision_core_logger_web_ready(d()->root) ? 'kept' : 'none', '@dir' => ($psr_dir === '') ? d()->root : dirname($psr_dir) . '/._orig_core')), 'info');
    $drush8_why = '';
    $drush8_state = _provision_lock_stock_regime(d()->root, $drush8_why);
    drush_log(dt('CHECK/CODE/DRUSH8 =@state= FOR @webRoot@why', array('@state' => $drush8_state, '@webRoot' => d()->root, '@why' => ($drush8_why === '') ? '' : ': ' . $drush8_why)), 'info');
  }
  else {
    drush_log(dt('CHECK/CODE/VERSION =@coreVersion= FOR @webRoot', array('@coreVersion' => drush_drupal_major_version(), '@webRoot' => d()->root)), 'info');
  }
}

/**
 * Return the first existing path from a candidate list, or '' if none exist.
 *
 * Used to resolve the site-local-vs-above vendor layout the same way the
 * lock/unlock bodies do (d()->root/vendor/... vs d()->root/../vendor/...).
 */
function _provision_first_existing($paths) {
  foreach ($paths as $p) {
    if (file_exists($p)) {
      return $p;
    }
  }
  return '';
}

/**
 * Whether a task must lock the site-local Drush before it bootstraps.
 *
 * The patch flags alone miss a codebase whose patches are on but whose
 * psr/log is the genuine typed package again (an unlock window that died
 * before its re-lock, a tenant composer run) and a locked tree that still
 * owes the web its stock copies; the lock-state term sees both. Verify has
 * asked all three for a while, while every other task asked the flags alone
 * and so bootstrapped Drupal on such a tree. One predicate for every task now.
 * provision_check_codebase_status() must have run first.
 *
 * A platform whose lock dirs are open (vendor/drush and the console Input and
 * Style dirs readable) is reached only because every site and platform task
 * dispatches at DRUSH_BOOTSTRAP_DRUSH and bootstraps the root in a hook
 * (provision_task_root_bootstrap()): a root bootstrap at dispatch registers
 * the platform's autoloader before Drush 8 declares its console adapters, and
 * the task dies there on the modern console before any hook runs.
 *
 * Where every Drush 8 binds the typed psr/log (_provision_lock_keeps_stock())
 * a locked Drupal 10 or 11 tree keeps its core logger files stock, so the
 * core term asks for stock files instead of patched ones. A de-typed tree
 * whose conversion is deferred (see _provision_lock_stock_regime()) is asked
 * the de-typed way and needs no lock until it can be converted.
 */
function provision_drush_local_lock_needed() {
  $version = drush_drupal_major_version();
  if (($version == 10 || $version == 11 || $version == 12) && _provision_lock_keeps_stock(d()->root)) {
    return !d()->isConsolePatched || !d()->isCoreStock
      || in_array(provision_drush_local_lock_state(), array('unlocked', 'partial'), TRUE);
  }
  return !d()->isConsolePatched || !d()->isCorePatched
    || in_array(provision_drush_local_lock_state(), array('unlocked', 'partial'), TRUE);
}

/**
 * Derive the site-local Drush lock state purely from on-disk reality.
 *
 * No marker/pid files: state is read from the patch sentinels (set by
 * provision_check_codebase_status, which MUST have run first) and the actual
 * permission bits the lock (0400) / unlock (0775 in a tenant codebase, 0755
 * elsewhere: _provision_open_mode()) apply to vendor/drush and the Symfony
 * console Input/Style dirs. Patch-state is authoritative where patch
 * templates exist (D10 to D12); for pre-D10 and D13+ the lock is the chmod alone,
 * so perm-bits are the only signal. Any patch-vs-perm disagreement (the
 * interrupted-run signature) returns 'partial' so the caller runs the body,
 * whose per-step guards converge only the still-needed work.
 *
 * @return string  'locked' | 'unlocked' | 'partial' | 'unknown'
 */
function provision_drush_local_lock_state() {
  $drush = _provision_first_existing(array(
    d()->root . '/vendor/drush',
    d()->root . '/../vendor/drush',
  ));
  $inp = _provision_first_existing(array(
    d()->root . '/vendor/symfony/console/Input',
    d()->root . '/../vendor/symfony/console/Input',
  ));
  $sty = _provision_first_existing(array(
    d()->root . '/vendor/symfony/console/Style',
    d()->root . '/../vendor/symfony/console/Style',
  ));

  // Cannot resolve the lock targets -> unknown; the caller runs the body whose
  // exists() guards no-op safely.
  if (empty($drush) || empty($inp) || empty($sty)) {
    return 'unknown';
  }

  // A Drush whose package Composer's autoloader loads a file from (Drush 15)
  // keeps vendor/drush traversable in both states, so there the console
  // directories alone tell locked from unlocked; a vendor/drush an older lock
  // left at 0400 reads 'partial', and the lock body opens it again.
  if (_provision_drush_in_autoload_files(d()->root)) {
    $drush_open = ((fileperms($drush) & 0500) === 0500);
    $bits_locked = $drush_open
      && ((fileperms($inp) & 0777) === 0400)
      && ((fileperms($sty) & 0777) === 0400);
    $bits_unlocked = $drush_open
      && ((fileperms($inp) & 0777) === _provision_open_mode($inp))
      && ((fileperms($sty) & 0777) === _provision_open_mode($sty));
  }
  else {
    $bits_locked = ((fileperms($drush) & 0777) === 0400)
      && ((fileperms($inp) & 0777) === 0400)
      && ((fileperms($sty) & 0777) === 0400);
    $bits_unlocked = ((fileperms($drush) & 0777) === _provision_open_mode($drush))
      && ((fileperms($inp) & 0777) === _provision_open_mode($inp))
      && ((fileperms($sty) & 0777) === _provision_open_mode($sty));
  }

  $version = drush_drupal_major_version();

  // The psr/log term (Drupal 10+): the de-typed Aegir overlay belongs to the
  // locked state, the genuine typed package to the unlocked one, read from
  // the interface file itself. A codebase without the package, or one whose
  // interface cannot be read, carries no signal; a disagreement with the
  // patch flags or the bits is the partial state whose body converges it.
  $psr_detyped = NULL;
  if ($version >= 10) {
    $psr_dir = _provision_psr_log_dir(d()->root);
    if ($psr_dir !== '') {
      $psr_detyped = _provision_psr_log_detyped($psr_dir);
    }
  }

  // Where every Drush 8 binds the typed psr/log, a locked tree keeps the
  // genuine package and, on Drupal 10 and 11, stock core logger files: only
  // the console patch and the modes tell locked from unlocked. A de-typed
  // tree whose conversion is deferred reads as the de-typed lock reads it.
  $typed_drush = ($version >= 10) && _provision_lock_keeps_stock(d()->root);

  if ($version == 10 || $version == 11 || $version == 12) {
    // Built-state gate: trust the patch flags only on a demonstrably built tree.
    if (!is_dir(d()->symfonyDir)) {
      return 'unknown';
    }
    if ($typed_drush) {
      if (d()->isCoreStock && d()->isConsolePatched && $bits_locked && $psr_detyped !== TRUE) {
        return 'locked';
      }
    }
    elseif (d()->isCorePatched && d()->isConsolePatched && $bits_locked && $psr_detyped !== FALSE) {
      // The web serves a locked codebase from the stock copies the lock
      // keeps of the core logger files. A locked tree without them (locked
      // before they existed, core moved on since) is one the lock body still
      // has to finish; its other steps find nothing left to do. Asked only
      // of a tree the lock body can serve (see the helper): one it cannot
      // stays 'locked', exactly as it read before the copies existed.
      if (_provision_core_logger_stock_due(d()->root)) {
        return 'partial';
      }
      return 'locked';
    }
    if (d()->isCoreStock && !d()->isConsolePatched && $bits_unlocked && $psr_detyped !== TRUE) {
      return 'unlocked';
    }
    return 'partial';
  }

  // Pre-D10 and D13+: no patch templates; the lock is the chmod alone.
  if ($bits_locked && ($typed_drush ? $psr_detyped !== TRUE : $psr_detyped !== FALSE)) {
    return 'locked';
  }
  if ($bits_unlocked && $psr_detyped !== TRUE) {
    return 'unlocked';
  }
  return 'partial';
}

/**
 * The interpreter websh gives a platform's tasks, read in its docroot.
 *
 * websh launches a line that starts with composer on the PHP it picks for the
 * folder the line runs in: a cli-per-platform.info line for it, then a
 * phpNN.info switch, then cli.info. Every task of the platform is matched by
 * its docroot, the alias's root, and a line keyed at a docroot named neither
 * web, docroot nor html does not cover the project folder above it, so the
 * probe runs there. "composer --version" names the PHP it ran on. The folder
 * is there by now even on a build's first Verify, whose own backend websh
 * started before it existed, on the account's PHP. '' when no interpreter is
 * named or it cannot run.
 *
 * @param string $dir
 *   The platform's docroot.
 *
 * @return string
 */
function _provision_codebase_task_php($dir) {
  $dir = rtrim((string) $dir, '/');
  if ($dir === '' || !is_dir($dir) || !drush_shell_cd_and_exec($dir, 'composer --version --no-interaction')) {
    return '';
  }
  foreach (drush_shell_exec_output() as $line) {
    if (preg_match('#^PHP version [0-9]\S* \((/\S+)\)#', trim((string) $line), $m)) {
      return is_executable($m[1]) ? $m[1] : '';
    }
  }
  return '';
}

/**
 * The composer command for the Drush step, on the PHP the platform's tasks run.
 *
 * The check and the require both run Composer by name on the interpreter
 * _provision_codebase_task_php() read, the require behind its time limit (a
 * line websh runs as typed, on the server's default PHP, when not given one),
 * so the check judges the PHP the require resolves for, and the Drush it adds
 * keeps the floor of the PHP the platform's tasks run on. This process's PHP
 * where no interpreter was read; plain composer where neither interpreter or
 * /usr/local/bin/composer is there (never on a BOA server).
 *
 * @param string $php
 *   The interpreter read in the docroot, or ''.
 *
 * @return string
 */
function _provision_composer_on_task_php($php = '') {
  if ($php === '' || !is_executable($php)) {
    $php = (defined('PHP_BINARY') && PHP_BINARY !== '' && is_executable(PHP_BINARY)) ? PHP_BINARY : '';
  }
  $bin = '/usr/local/bin/composer';
  if ($php === '' || !is_file($bin)) {
    return 'composer';
  }
  return escapeshellarg($php) . ' ' . escapeshellarg($bin);
}

/**
 * The composer command a missing Drush may be required with here, or ''.
 *
 * The three cases that rule the require out before it starts, each logged as
 * an advisory: composer patches in the codebase, a composer.json the backend
 * cannot write, and a lock that does not accept the PHP the platform's tasks
 * run (why each does: _provision_require_site_local_drush()). Nothing in the
 * codebase changes, so a caller may ask before it opens anything.
 *
 * @param string $approot
 *   The codebase root.
 * @param string $docroot
 *   The platform's docroot, where its tasks' PHP is read.
 *
 * @return string
 */
function _provision_require_drush_composer($approot, $docroot = '') {
  if (_provision_codebase_has_composer_patches($approot)) {
    drush_log(dt('DRUSH/DRUSH skipped composer require drush/drush in @root: the codebase carries composer patches, and a resolve on this box would re-install the patched packages without their patches; it keeps no site-local Drush until it is built with one', array(
      '@root' => $approot,
    )), 'advisory');
    return '';
  }
  // A codebase the backend cannot write is its owner's.
  if (!is_writable(rtrim($approot, '/') . '/composer.json')) {
    drush_log(dt('DRUSH/DRUSH skipped composer require drush/drush in @root: composer.json is not writable by the backend, the codebase belongs to its owner; it keeps no site-local Drush until it is built with one', array(
      '@root' => $approot,
    )), 'advisory');
    return '';
  }
  $composer = _provision_composer_on_task_php(_provision_codebase_task_php($docroot !== '' ? $docroot : $approot));
  $check = drush_shell_cd_and_exec($approot, $composer . ' check-platform-reqs --no-plugins --no-interaction');
  $check_output = implode('', drush_shell_exec_output());
  if (!$check) {
    drush_log(dt('DRUSH/DRUSH skipped composer require drush/drush in @root: the codebase lock does not accept this PHP, so no resolve was started and the codebase is left as it was; it keeps no site-local Drush until it is built with one: @out', array(
      '@root' => $approot,
      '@out' => $check_output,
    )), 'advisory');
    return '';
  }
  return $composer;
}

/**
 * Bring the site-local Drush into a platform that ships without one.
 *
 * Runs composer require drush/drush in the codebase root, but only after
 * composer's own check of the lock's platform requirements against THIS PHP
 * passes. Measured 2026-09-17 on Opigno LMS 3.2.7 and Open Social 13.1.0
 * platforms (no vendor/drush in the tarball) verified on an instance whose
 * PHP CLI is 8.5 while the platforms' locks cap PHP at 8.4: composer-patches
 * first deleted every patched package "so that it can be re-installed and
 * re-patched", then the resolve failed on the PHP requirement and composer
 * reverted composer.json and composer.lock only -- calendar and h5p
 * (Opigno) and simple_oauth (Open Social) were gone from modules/contrib,
 * and every Opigno site install died on "Required modules not found". A
 * resolve the lock already rules out must therefore never start; that is
 * what check-platform-reqs decides, with no operation and nothing removed.
 * The plugins stay ON for the require itself: a require that succeeds with
 * them off makes composer forget where composer/installers placed every
 * drupal-* package, re-install those into vendor/ and point the autoloader
 * there while the docroot keeps the old trees -- worse than the failure.
 * A codebase that carries composer patches never gets the on-box require at
 * all: measured on the same Opigno platform under a PHP the lock accepts, a
 * SUCCESSFUL require re-installed the patched calendar and h5p packages and
 * composer-patches then logged "Could not apply patch! Skipping" for every
 * one of their patches -- the platform kept running on unpatched modules.
 * The build box applies those patches; a box never can. A codebase whose
 * composer.json the backend cannot write is its owner's (a tenant's build in
 * ~/static, owned by the account's FTP user once the ownership step ran):
 * the require could only fail there, so it is skipped too. The skips are
 * logged as advisories (the condition is permanent for that platform and
 * must not turn every later task into a WARNING); a require that still
 * fails is a warning carrying composer's own message.
 *
 * Drupal 12 asks for a released Drush 15 only (^15@stable, which holds
 * even where the codebase allows dev stability): a box never pulls a
 * development Drush into a platform. Drush 15 has no drush.php and runs
 * under core's dr, which this backend's install, database updates and start
 * check run for such a codebase (_provision_codebase_cli()); Drush 14 will
 * never be released. Beside it the require names chi-teck/
 * drupal-code-generator:^4@dev: Drush 15 needs that package, its releases
 * stop at Symfony 7 (4.2.0), and only its development branch takes the
 * Symfony 8 of Drupal 12. Composer reads a stability flag from the project
 * alone, never from a dependency, so Drush 15 by itself does not resolve on
 * a stock Drupal 12 codebase. --prefer-stable takes a release of the
 * generator over its branch as soon as one accepts Symfony 8. Measured
 * 2027-01-01 on a stock Drupal 12.0.1 codebase: the two packages are added
 * and nothing else in the lock moves. A require composer refuses changes
 * nothing and is the warning every major gets.
 *
 * Composer's security advisory block stays on for every require here. A
 * require judges the packages it adds, not the ones the lock holds: measured
 * the same day on stock 9.5, 10.6, 11.4, 11.5 and 12.0 codebases, whose
 * locks hold packages with open advisories, each resolves and moves none of
 * them. Only a codebase without a composer.lock is resolved whole, its core
 * included, and there the block may refuse the require, which leaves the
 * codebase as it was.
 *
 * A Drupal 11.5 or newer codebase before 12 asks for Drush 13
 * (drush/drush:^13). The bare require picks Drush 15 there and writes ^15.0
 * (measured on 11.5.1); Drush 13 supports 11.5 and keeps the drush.php that
 * site owners' vdrush runs, which BOA's own 11.5 builds carry too, and a
 * codebase that brings its own Drush 15 runs under dr all the same. An
 * older core cannot take Drush 15 and keeps the commands below.
 * The core version is read from what composer recorded, else from the
 * codebase's core/lib/Drupal.php.
 *
 * A codebase on a Symfony Console older than 7.4 asks for Drush with three
 * Robo releases ruled out. consolidation/robo 5.2.1, 5.2.2 and 5.2.3 call
 * Symfony Console's Application::addCommand(), which exists only from
 * Symfony Console 7.4, while their own constraints allow Symfony 6 and
 * every Symfony 7. On an older Console the bare require resolved one of
 * them and the Drush it installed died at start on "Call to undefined
 * method Drush\Application::addCommand()": no database update could run on
 * that platform, and a codebase that has a Drush never gets this require
 * again. Measured 2026-11-13 on a fresh Drupal 10.6.21 codebase: Drush
 * 13.8.1 with Robo 5.2.3 and Symfony Console 6.4.50 fatal, with Robo 5.1.1
 * running; 2026-11-16 the same on Drupal 11.1.10 and its Symfony Console
 * 7.2.9. The constraint names those releases alone (consolidation/robo
 * issue 1199 is fixed on its 5.x branch after 5.2.3), so it lets every
 * later release in and never holds the codebase back; written without a
 * shell operator, it reads the same whichever shell runs the line.
 *
 * The rule follows the Console the codebase installed, never its major:
 * Drupal 10 keeps Symfony 6, Drupal 11.0 has Console 7.1, 11.1 has 7.2 and
 * 11.2 has 7.3 until 11.2.11; only 11.2.12 and later run on 7.4. The
 * version is read from what composer recorded
 * (vendor/composer/installed.json), which a locked platform still shows. A
 * Console from 7.4 on keeps the bare require, so its composer.json gains no
 * root requirement it does not need; so does a Console older than 6, which
 * those releases do not accept (the legacy majors take a Drush that never
 * asks for Robo 5). Where no Console version can be read the major decides:
 * Drupal 10 gets the constraint, every other major the bare require.
 */
function _provision_require_site_local_drush($approot, $docroot = '') {
  $composer = _provision_require_drush_composer($approot, $docroot);
  if ($composer === '') {
    return FALSE;
  }
  $major = drush_drupal_major_version();
  // The Symfony Console and the Drupal core the codebase installed, as
  // composer recorded them.
  $console = '';
  $core = '';
  $installed_path = rtrim($approot, '/') . '/vendor/composer/installed.json';
  if (is_readable($installed_path)) {
    $installed = json_decode(file_get_contents($installed_path), TRUE);
    $packages = (is_array($installed) && isset($installed['packages'])) ? $installed['packages'] : $installed;
    if (is_array($packages)) {
      foreach ($packages as $entry) {
        if (!is_array($entry) || !isset($entry['name']) || !isset($entry['version'])) {
          continue;
        }
        if ($entry['name'] === 'symfony/console' && $console === '') {
          $console = ltrim((string) $entry['version'], 'vV');
        }
        elseif ($entry['name'] === 'drupal/core' && $core === '') {
          $core = ltrim((string) $entry['version'], 'vV');
        }
      }
    }
  }
  if (!preg_match('/^[0-9]+\.[0-9]+/', $core)) {
    // Not recorded: the core's own version constant, in the docroot or the root.
    $core = '';
    foreach (array('/web', '/docroot', '/html', '') as $docroot) {
      $drupal_php = rtrim($approot, '/') . $docroot . '/core/lib/Drupal.php';
      if (is_readable($drupal_php) && preg_match("/const VERSION = '([0-9]+\\.[0-9]+[^']*)'/", (string) file_get_contents($drupal_php), $m)) {
        $core = $m[1];
        break;
      }
    }
  }
  // Drupal 11.5 and newer before Drupal 12, where Drush 15 could install.
  $cap_drush = FALSE;
  if (preg_match('/^([0-9]+)\.([0-9]+)/', $core, $m)) {
    $cap_drush = ((int) $m[1] == 11 && (int) $m[2] >= 5);
  }
  if (preg_match('/^[0-9]+\.[0-9]+/', $console)) {
    $hold_robo = version_compare($console, '6', '>=') && version_compare($console, '7.4', '<');
  }
  else {
    // No version to read: the major decides, as it did before.
    $hold_robo = ($major == 10);
  }
  $package = '';
  // The task holds the account's queue while it runs, as the platform
  // builds' own steps do, so the resolve gets the same 45 minutes: timeout
  // stops composer and everything it started (KILL ten seconds after TERM).
  // They run in a process group of their own, so an interrupt of a Verify
  // run by hand no longer reaches composer; the limit still ends it.
  $limit = 2700;
  $bounded = is_executable('/usr/bin/timeout') ? '/usr/bin/timeout -k 10 ' . $limit . ' ' : '';
  // A require killed from outside, by the limit or otherwise, cannot put
  // back what it rewrote, as one that fails by itself does: the two files
  // it edits are kept, and what it adds is noted, to be undone.
  $app = rtrim($approot, '/');
  $kept = array();
  $absent = array();
  foreach (array('composer.json', 'composer.lock') as $name) {
    $file = $app . '/' . $name;
    if ($bounded === '') {
      continue;
    }
    if (is_file($file) && !is_link($file)) {
      $text = @file_get_contents($file);
      if ($text !== FALSE) {
        $kept[$file] = $text;
      }
    }
    elseif (!file_exists($file) && !is_link($file)) {
      $absent[] = $file;
    }
  }
  $drush_dir = $app . '/vendor/drush';
  $drush_dir_was = file_exists($drush_dir) || is_link($drush_dir);
  $started = time();
  if ($major == 12) {
    // Drush 15 needs the generator's development branch on this core.
    $generator = 'chi-teck/drupal-code-generator:^4@dev';
    $package = 'drush/drush:^15@stable';
    $result = drush_shell_cd_and_exec($approot, $bounded . $composer . ' require %s %s --prefer-stable --no-interaction --no-progress', $generator, $package);
    $package = $generator . ' ' . $package;
  }
  elseif ($cap_drush) {
    $package = 'drush/drush:^13';
    $result = drush_shell_cd_and_exec($approot, $bounded . $composer . ' require %s --no-interaction --no-progress', $package);
  }
  elseif ($hold_robo) {
    $package = 'consolidation/robo:!=5.2.1,!=5.2.2,!=5.2.3';
    $result = drush_shell_cd_and_exec($approot, $bounded . $composer . ' require drush/drush %s --no-interaction --no-progress', $package);
  }
  else {
    $result = drush_shell_cd_and_exec($approot, $bounded . $composer . ' require drush/drush --no-interaction --no-progress');
  }
  $output = implode('', drush_shell_exec_output());
  $undone = (!$result && $bounded !== '') ? _provision_require_drush_undo($app, $kept, $absent, $drush_dir_was) : '';
  if (!$result && $bounded !== '' && (time() - $started) >= $limit) {
    drush_log(dt('DRUSH/DRUSH composer require drush/drush ran longer than @minutes minutes in @root and was stopped; @undone: @out', array(
      '@minutes' => (int) ceil($limit / 60),
      '@root' => $approot,
      '@undone' => $undone,
      '@out' => $output,
    )), 'warning');
    return $result;
  }
  if ($undone !== '' && strpos($undone, 'nothing to undo') !== 0) {
    drush_log(dt('DRUSH/DRUSH after the failed composer require in @root: @undone', array(
      '@root' => $approot,
      '@undone' => $undone,
    )), 'warning');
  }
  if ($result && $package !== '') {
    drush_log('DRUSH/DRUSH (' . $package . ') ' . $output);
  }
  elseif ($result) {
    drush_log("DRUSH/DRUSH " . $output);
  }
  else {
    drush_log(dt('DRUSH/DRUSH composer require drush/drush failed in @root; it keeps no site-local Drush: @out', array(
      '@root' => $approot,
      '@out' => $output,
    )), 'warning');
  }
  return $result;
}

/**
 * Undo what a composer require of Drush that did not end well left behind.
 *
 * A require killed from outside (the time limit, the OOM killer) cannot put
 * back the composer.json and composer.lock it rewrote, as one that fails by
 * itself does. Once Composer has recorded Drush in vendor/composer/
 * installed.json it has installed it and written the autoloader for it:
 * then every file is left as it is, since taking Drush out under that
 * autoloader would break every site of the codebase. Before that, the two
 * files go back to what they held, a file the run made goes, and a
 * vendor/drush the run placed goes too: no record lists it, and it would
 * keep the next Verify from requiring Drush again.
 *
 * @return string
 *   What was done, for the task log.
 */
function _provision_require_drush_undo($app, $kept, $absent, $drush_dir_was) {
  $installed = @file_get_contents($app . '/vendor/composer/installed.json');
  if (is_string($installed) && preg_match('/"name"\s*:\s*"drush\/drush"/', $installed)) {
    return 'composer had already installed Drush, so its files are left as they are';
  }
  $done = array();
  foreach ($kept as $file => $text) {
    clearstatcache();
    if (is_link($file)) {
      $done[] = basename($file) . ' is a link now and was not written back';
      continue;
    }
    $now = @file_get_contents($file);
    if ($now === $text) {
      continue;
    }
    $done[] = (@file_put_contents($file, $text) === strlen($text)) ? basename($file) . ' written back' : basename($file) . ' could not be written back';
  }
  foreach ($absent as $file) {
    if (is_file($file) && !is_link($file)) {
      $done[] = @unlink($file) ? basename($file) . ' removed' : basename($file) . ' could not be removed';
    }
  }
  $drush_dir = $app . '/vendor/drush';
  if (!$drush_dir_was && is_dir($drush_dir) && !is_link($drush_dir)) {
    _provision_recursive_delete($drush_dir);
    clearstatcache();
    $done[] = file_exists($drush_dir) ? 'vendor/drush could not be fully removed' : 'vendor/drush removed';
  }
  $text = $done ? implode(', ', $done) : 'nothing to undo';
  if (!file_exists($drush_dir)) {
    $text .= '; it keeps no site-local Drush';
  }
  return $text;
}

/**
 * Does this codebase already carry a site-local Drush?
 *
 * Read from the vendor/drush directory itself and from what composer
 * recorded (vendor/composer/installed.json), never from
 * vendor/drush/drush/drush.php: the platform lock holds vendor/drush at
 * 0400, which not even its owner can traverse, so on a locked platform that
 * file reads as missing, and the on-box require was started on a platform
 * that has Drush -- it rewrote composer.json and composer.lock and then
 * failed to install into the locked directory.
 */
function _provision_codebase_has_drush($approot) {
  $approot = rtrim($approot, '/');
  if (is_dir($approot . '/vendor/drush')) {
    return TRUE;
  }
  $installed_path = $approot . '/vendor/composer/installed.json';
  if (is_readable($installed_path)) {
    $installed = json_decode(file_get_contents($installed_path), TRUE);
    if (is_array($installed)) {
      // Composer 2 wraps the list in "packages"; composer 1 wrote the list.
      $packages = isset($installed['packages']) ? $installed['packages'] : $installed;
      if (is_array($packages)) {
        foreach ($packages as $package) {
          if (is_array($package) && isset($package['name']) && $package['name'] === 'drush/drush') {
            return TRUE;
          }
        }
      }
    }
  }
  return FALSE;
}

/**
 * Which command line a codebase brings, read without running anything.
 *
 * 'drush': a Drush below 15, run through vendor/drush/drush/drush.php as every
 * site-local step here runs it. 'dr': Drush 15 or newer, which has no
 * drush.php and no site:install and runs only under Drupal core's own console,
 * core/scripts/dr, through Composer's vendor/bin/dr with the two
 * autoload_runtime.php files Composer writes for it: core/scripts/dr run
 * directly looks for vendor/ beside the docroot and dies in a build that keeps
 * vendor/ above it. 'none': no Drush at all, or a Drush 15 whose dr cannot
 * start. Read from
 * what Composer recorded and from the entry files, never by running: the
 * platform lock holds vendor/drush (for a Drush below 15) and the console
 * closed at rest, so nothing site-local starts on a locked codebase, while
 * vendor/composer/installed.json stays readable.
 *
 * @param string $approot
 *   The codebase root (the directory holding vendor/).
 * @param string $docroot
 *   The docroot (the directory holding core/).
 *
 * @return array
 *   'kind' ('drush', 'dr' or 'none'), 'version' (drush/drush as Composer
 *   recorded it, or ''), 'dr' (vendor/bin/dr for kind 'dr', else '') and
 *   'why' (one line saying how the kind was read).
 */
function _provision_codebase_cli($approot, $docroot) {
  $approot = rtrim($approot, '/');
  $docroot = rtrim($docroot, '/');
  $version = '';
  $installed_path = $approot . '/vendor/composer/installed.json';
  if (is_readable($installed_path)) {
    $installed = json_decode((string) file_get_contents($installed_path), TRUE);
    // Composer 2 wraps the list in "packages"; composer 1 wrote the list.
    $packages = (is_array($installed) && isset($installed['packages'])) ? $installed['packages'] : $installed;
    if (is_array($packages)) {
      foreach ($packages as $package) {
        if (is_array($package) && isset($package['name']) && $package['name'] === 'drush/drush') {
          $version = isset($package['version']) ? (string) $package['version'] : '';
          break;
        }
      }
    }
  }
  // The major as Composer recorded the version (15.0.0, v15.0.0, 15.x-dev,
  // dev-15.x); 0 when it says none (dev-main).
  $major = 0;
  if (preg_match('/^v?([0-9]+)\./', $version, $m)) {
    $major = (int) $m[1];
  }
  elseif (preg_match('/^dev-([0-9]+)\./', $version, $m)) {
    $major = (int) $m[1];
  }
  $drush_php = is_file($approot . '/vendor/drush/drush/drush.php');
  // The lock closes vendor/drush (0400) only under a Drush that Composer does
  // not autoload a file from, which is a Drush below 15: drush.php reads as
  // missing there, and a version that names no major (a fork's dev-<branch>)
  // would otherwise read as Drush 15.
  $drush_closed = !$drush_php && is_dir($approot . '/vendor/drush')
    && ((fileperms($approot . '/vendor/drush') & 0100) === 0)
    && !_provision_drush_in_autoload_files($approot);
  $has_drush = ($version !== '' || $drush_php || is_dir($approot . '/vendor/drush/drush'));
  $result = array('kind' => 'none', 'version' => $version, 'dr' => '', 'why' => '');
  if (!$has_drush) {
    $result['why'] = 'no drush/drush in this codebase';
    return $result;
  }
  if (($major > 0 && $major < 15) || ($major === 0 && ($drush_php || $drush_closed))) {
    $result['kind'] = 'drush';
    $result['why'] = 'drush/drush ' . ($version !== '' ? $version : 'of no recorded version') . ' runs through drush.php';
    return $result;
  }
  // Composer writes its bin proxies to config.bin-dir, vendor/bin unless the
  // project names another.
  $bin_dir = 'vendor/bin';
  $json = is_readable($approot . '/composer.json') ? json_decode((string) file_get_contents($approot . '/composer.json'), TRUE) : NULL;
  if (is_array($json) && isset($json['config']['bin-dir']) && is_string($json['config']['bin-dir'])) {
    $named = trim(str_replace('{$vendor-dir}', 'vendor', $json['config']['bin-dir']), '/');
    if ($named !== '' && strpos($named, '..') === FALSE) {
      $bin_dir = $named;
    }
  }
  $dr = $approot . '/' . $bin_dir . '/dr';
  $core_dr = is_file($docroot . '/core/scripts/dr');
  $runtime = is_file($approot . '/vendor/autoload_runtime.php') && is_file($docroot . '/autoload_runtime.php');
  if ($core_dr && is_file($dr) && $runtime) {
    $result['kind'] = 'dr';
    $result['dr'] = $dr;
    $result['why'] = 'drush/drush ' . ($version !== '' ? $version : 'of no recorded version') . ' has no drush.php; it runs under core\'s dr';
    return $result;
  }
  $missing = !$core_dr ? 'no core/scripts/dr' : (!is_file($dr) ? 'no ' . $bin_dir . '/dr' : 'no autoload_runtime.php');
  $result['why'] = 'drush/drush ' . ($version !== '' ? $version : 'of no recorded version') . ' has no drush.php, and core\'s dr cannot start here (' . $missing . ')';
  return $result;
}

/**
 * Run the codebase's own Drush once: does it start?
 *
 * A Drush that is installed and dies at start looks sound everywhere else:
 * the platform verifies, and the first sign is a deploy whose updatedb
 * cannot run. Its --version is the cheapest run that loads its whole
 * application, on the backend's own interpreter as every site-local run
 * here (_provision_site_local_drush_cmd()). A Drush 15 codebase runs core's
 * dr instead, from the docroot (_provision_site_local_dr_cmd()): its version
 * line names Drupal, and it needs no site. Only a tree that can load it
 * gives a verdict: on a locked Drupal 10+ codebase no site-local Drush
 * starts, sound or not, so callers ask
 * _provision_site_local_drush_runnable() first.
 *
 * @param string $approot
 *   The codebase root (the directory holding vendor/).
 * @param string $docroot
 *   The docroot (the directory holding core/), to tell a Drush 15 codebase;
 *   without it the codebase's drush.php is run.
 *
 * @return array
 *   'started' (bool) and 'line' (string): the version line of a Drush that
 *   starts, else the line it printed that says why it does not.
 */
function _provision_site_local_drush_start($approot, $docroot = '') {
  $approot = rtrim($approot, '/');
  $cli = ($docroot !== '') ? _provision_codebase_cli($approot, $docroot) : array('kind' => 'drush');
  if ($cli['kind'] === 'dr' && function_exists('_provision_site_local_dr_cmd')) {
    $started = (bool) drush_shell_cd_and_exec(rtrim($docroot, '/'), _provision_site_local_dr_cmd($cli['dr'], '', array('--version')));
  }
  else {
    $started = (bool) drush_shell_cd_and_exec($approot, _provision_site_local_drush_cmd(array('--version')));
  }
  return array(
    'started' => $started,
    'line' => _provision_site_local_drush_line(drush_shell_exec_output(), $started),
  );
}

/**
 * The one line of a site-local Drush run worth quoting.
 *
 * Of a Drush that started, its version line; of one that did not, the first
 * line naming an error, else the first line it printed. Control characters
 * go, and the line is cut to a length a task log shows whole.
 *
 * @param array $output
 *   The run's output lines.
 * @param bool $started
 *   Whether the run exited 0.
 *
 * @return string
 *   The line, or '' when the run printed nothing.
 */
function _provision_site_local_drush_line($output, $started) {
  $first = '';
  $picked = '';
  foreach ((array) $output as $line) {
    $line = trim(preg_replace('/[\x00-\x1F\x7F]+/', ' ', (string) $line));
    if ($line === '') {
      continue;
    }
    if ($first === '') {
      $first = $line;
    }
    if ($started ? (stripos($line, 'Drush') !== FALSE && preg_match('/[0-9]+\.[0-9x]/', $line)) : preg_match('/(fatal error|uncaught|exception|call to undefined|\berror\b|requires php)/i', $line)) {
      $picked = $line;
      break;
    }
  }
  $line = ($picked !== '') ? $picked : $first;
  if (strlen($line) > 300) {
    $line = substr($line, 0, 297) . '...';
  }
  return $line;
}

/**
 * The Robo and Symfony Console a codebase installed, when the pair cannot run.
 *
 * consolidation/robo 5.2.1, 5.2.2 and 5.2.3 call a Symfony Console method that
 * exists only from 7.4 (see _provision_require_site_local_drush()). Read from
 * what composer recorded, which a locked platform still shows. It names a
 * known cause for a Drush already seen not to start, and is never a verdict
 * by itself: a Drush that brings the method itself runs on that pair.
 *
 * @param string $approot
 *   The codebase root.
 *
 * @return array|false
 *   array('robo' => version, 'console' => version), or FALSE.
 */
function _provision_codebase_robo_misfit($approot) {
  $installed_path = rtrim($approot, '/') . '/vendor/composer/installed.json';
  if (!is_readable($installed_path)) {
    return FALSE;
  }
  $installed = json_decode(file_get_contents($installed_path), TRUE);
  if (!is_array($installed)) {
    return FALSE;
  }
  $packages = isset($installed['packages']) ? $installed['packages'] : $installed;
  if (!is_array($packages)) {
    return FALSE;
  }
  $robo = '';
  $console = '';
  foreach ($packages as $package) {
    if (!is_array($package) || !isset($package['name']) || !isset($package['version'])) {
      continue;
    }
    if ($package['name'] === 'consolidation/robo') {
      $robo = ltrim((string) $package['version'], 'vV');
    }
    elseif ($package['name'] === 'symfony/console') {
      $console = ltrim((string) $package['version'], 'vV');
    }
  }
  if (in_array($robo, array('5.2.1', '5.2.2', '5.2.3'), TRUE) && $console !== '' && version_compare($console, '7.4', '<')) {
    return array('robo' => $robo, 'console' => $console);
  }
  return FALSE;
}

/**
 * The warning for a codebase whose own Drush is there and cannot start.
 *
 * One plain statement of what it costs and what ends it. A registered
 * codebase is never repaired in place here: BOA adds a Drush only to a
 * codebase without one, and the fix is a fresh build and a Migrate, as for
 * every code change.
 *
 * @param string $tag
 *   The log marker the line starts with.
 * @param string $approot
 *   The codebase root.
 * @param string $line
 *   What the Drush printed (_provision_site_local_drush_line()).
 *
 * @return string
 *   The message, for a warning.
 */
function _provision_site_local_drush_dead_text($tag, $approot, $line, $kind = 'drush') {
  // Drush 15 runs under core's dr: name what does not start.
  $what = ($kind === 'dr') ? dt("core's dr (Drush 15)") : dt("the platform's own Drush");
  // A Drush that stops because this PHP is below what the codebase's packages
  // require is sound: it is the PHP the platform's tasks run that is wrong,
  // and a rebuild under the same PHP would not change it. Composer's own
  // platform check and Drush's say so in their first line.
  if (preg_match('/(dependencies require a PHP version|requires? PHP (version )?[>=0-9])/i', $line)) {
    return dt("@p @what in @root does not start on PHP @php, the PHP this platform's tasks run@line. No site on this platform gets its database updates when it is migrated, cloned or restored here. Name a PHP the codebase accepts for the platform in ~/static/control/cli-per-platform.info, then run Verify on the platform.", array(
      '@p' => $tag,
      '@what' => $what,
      '@root' => rtrim($approot, '/'),
      '@php' => PHP_MAJOR_VERSION . '.' . PHP_MINOR_VERSION,
      '@line' => ' (' . $line . ')',
    ));
  }
  $text = dt("@p @what in @root cannot start@line. No site on this platform gets its database updates when it is migrated, cloned or restored here, and it fails the same way for its sites on the command line. The codebase is not repaired in place: build it again with a Drush that starts, add that build as a new platform and move the sites onto it with Migrate.", array(
    '@p' => $tag,
    '@what' => $what,
    '@root' => rtrim($approot, '/'),
    '@line' => ($line === '') ? '' : ' (' . $line . ')',
  ));
  $misfit = _provision_codebase_robo_misfit($approot);
  if ($misfit) {
    $text .= ' ' . dt('This build holds consolidation/robo @robo, which cannot run on its Symfony Console @console: require Drush with those releases ruled out, composer require drush/drush "consolidation/robo:!=5.2.1,!=5.2.2,!=5.2.3"', array(
      '@robo' => $misfit['robo'],
      '@console' => $misfit['console'],
    ));
  }
  return $text;
}

/**
 * Record, or ask, whether this process has run the platform's own Drush once.
 *
 * In-process only, like _provision_drush_local_unlocked_here(): a task's
 * verdict on its platform's Drush is given once, by whichever of its steps
 * runs that Drush first.
 *
 * @param string $root
 *   The platform root.
 * @param bool $mark
 *   TRUE to record $root.
 *
 * @return bool
 *   Whether this process has run it for $root (before any mark).
 */
function _provision_site_local_drush_checked($root, $mark = FALSE) {
  static $roots = array();
  $real = realpath($root);
  $key = ($real !== FALSE) ? $real : rtrim($root, '/');
  $seen = isset($roots[$key]);
  if ($mark) {
    $roots[$key] = TRUE;
  }
  return $seen;
}

/**
 * Can this codebase load its own Drush right now?
 *
 * Yes only for a tree that is open and stock: the three lock directories
 * traversable, the console and core logger files as their packages ship
 * them, the genuine psr/log in place. A locked tree and one caught between
 * the two states answer no, and so does a codebase without a Drush: a start
 * check there would call a sound platform dead. A Drush 15 codebase, which has
 * no drush.php, counts when core's dr can run it (_provision_codebase_cli()).
 *
 * @param string $root
 *   The platform root (d()->root).
 *
 * @return string
 *   The codebase root when its Drush can be run, else ''.
 */
function _provision_site_local_drush_runnable($root) {
  $approot = findAppRoot($root);
  if (empty($approot)) {
    return '';
  }
  if (!is_file($approot . '/vendor/drush/drush/drush.php')) {
    $cli = _provision_codebase_cli($approot, $root);
    if ($cli['kind'] !== 'dr') {
      return '';
    }
  }
  foreach (array('/vendor/drush', '/vendor/symfony/console/Input', '/vendor/symfony/console/Style') as $dir) {
    if (!is_dir($approot . $dir) || (fileperms($approot . $dir) & 0500) !== 0500) {
      return '';
    }
  }
  provision_check_codebase_status();
  if (d()->isConsolePatched || !d()->isCoreStock) {
    return '';
  }
  $psr_dir = _provision_psr_log_dir($root);
  if ($psr_dir !== '' && _provision_psr_log_detyped($psr_dir) !== FALSE) {
    return '';
  }
  return $approot;
}

/**
 * Say so when a platform's own Drush is installed and cannot start.
 *
 * For the two moments a platform stands open and settled without a deploy
 * running: the lock that closes a window this process did not open (a
 * codebase's first lock at its first Verify, and the lock after an Unlock
 * Local Drush task), before it changes anything, and the end of the Unlock
 * Local Drush task itself. Drupal 10 and newer only: their database updates
 * run on that Drush alone. A lock that finds the platform closed checks
 * nothing, so a platform whose state is permanent is named once per window
 * and never on every task.
 *
 * @param string $root
 *   The platform root (d()->root).
 * @param string $tag
 *   The log marker of the warning.
 *
 * @return bool|null
 *   TRUE when the Drush starts, FALSE when it does not (the warning is
 *   logged here), NULL when the tree gives no verdict.
 */
function _provision_site_local_drush_note_dead($root, $tag = 'DRUSH/LOCAL/DEAD') {
  if (drush_drupal_major_version() < 10 || !function_exists('_provision_site_local_drush_cmd')) {
    return NULL;
  }
  // One run and one verdict per process: a deploy's update window has run
  // this Drush already (and said so when it did not start), and a lock that
  // closes that window finds no marker when its vendor/drush could not be
  // closed (_provision_drush_local_unlocked_here() marks only a closed one).
  if (_provision_site_local_drush_checked($root)) {
    return NULL;
  }
  $approot = _provision_site_local_drush_runnable($root);
  if ($approot === '') {
    return NULL;
  }
  _provision_site_local_drush_checked($root, TRUE);
  $cli = _provision_codebase_cli($approot, $root);
  $start = _provision_site_local_drush_start($approot, $root);
  if ($start['started']) {
    drush_log(dt('DRUSH/LOCAL/START @line', array('@line' => ($cli['kind'] === 'dr' ? 'dr: ' : '') . $start['line'])), 'info');
    return TRUE;
  }
  drush_log(_provision_site_local_drush_dead_text($tag, $approot, $start['line'], $cli['kind']), 'warning');
  return FALSE;
}

/**
 * Does this codebase carry composer patches?
 *
 * TRUE when composer.json declares extra.patches or extra.patches-file, or
 * the lock installs cweagans/composer-patches. Read from disk, no composer
 * run: this decides whether composer may run on the box at all.
 */
function _provision_codebase_has_composer_patches($approot) {
  $approot = rtrim($approot, '/');
  $json_path = $approot . '/composer.json';
  if (is_readable($json_path)) {
    $json = json_decode(file_get_contents($json_path), TRUE);
    if (is_array($json) && isset($json['extra']) && is_array($json['extra'])) {
      if (!empty($json['extra']['patches']) || !empty($json['extra']['patches-file'])) {
        return TRUE;
      }
    }
  }
  $lock_path = $approot . '/composer.lock';
  if (is_readable($lock_path)) {
    $lock = json_decode(file_get_contents($lock_path), TRUE);
    if (is_array($lock)) {
      foreach (array('packages', 'packages-dev') as $key) {
        if (!empty($lock[$key]) && is_array($lock[$key])) {
          foreach ($lock[$key] as $package) {
            if (isset($package['name']) && $package['name'] === 'cweagans/composer-patches') {
              return TRUE;
            }
          }
        }
      }
    }
  }
  return FALSE;
}

/**
 * Record, or ask, whether this backend process opened the lock on $root.
 *
 * A lock that closes a window the same task opened (a deploy's updatedb, a
 * Drupal 11 site install) leaves every other site's service container as it
 * was: only the task's own site ran site-local Drush in the window, and the
 * task rebuilds that one last. A lock that closes a window an EARLIER task
 * opened -- the Unlock Local Drush task, after which the account's own
 * site-local Drush may have compiled any site's container with its Drush-only
 * services (logger.drupaltodrush, whose class the lock makes unreadable) --
 * has no such guarantee, so provision_lock_drush_local_vnd() then rebuilds
 * every Drupal 8+ site of the platform with core's own rebuild.
 *
 * The unlock functions record a root only when they find the lock closed, so
 * an unlock that runs over an owner's open window leaves it foreign, and the
 * lock clears the record once it has read it, so a later window in the same
 * process is judged on its own. In-process only, by design: the window a task
 * opens ends with that task.
 *
 * @param string $root
 *   The platform root the lock works on.
 * @param bool $mark
 *   TRUE to record $root.
 * @param bool $clear
 *   TRUE to drop the record for $root (after it is read).
 *
 * @return bool
 *   Whether this process opened the lock on $root (before any clear).
 */
function _provision_drush_local_unlocked_here($root, $mark = FALSE, $clear = FALSE) {
  static $roots = array();
  $real = realpath($root);
  $key = ($real !== FALSE) ? $real : rtrim($root, '/');
  if ($mark) {
    $roots[$key] = TRUE;
  }
  $here = isset($roots[$key]);
  if ($clear) {
    unset($roots[$key]);
  }
  return $here;
}

/**
 * The last container write after a lock closed a foreign window.
 *
 * Runs core's own rebuild of every Drupal 8+ site of the platform once the
 * lock really holds: vendor/drush back at 0400, in the state the web now
 * serves. Drupal 8 and 9 need it as much as 10+: their lock is the chmod
 * alone, and the Drush 10 or 11 they carry compiles the same Drush-only
 * logger into the container. A lock whose chmod did not take leaves the local
 * Drush readable, so nothing it compiled can fail yet; the next lock that
 * closes the window runs the rebuild instead (and a Verify locks on that
 * partial state every time, so rebuilding here would repeat the platform-wide
 * run on each of them).
 *
 * @param bool $closes_foreign_window
 *   What provision_lock_drush_local_vnd() read before changing any mode.
 */
function _provision_drush_local_relock_rebuild($closes_foreign_window) {
  if (!$closes_foreign_window || drush_drupal_major_version() < 8) {
    return;
  }
  if (_provision_drush_local_lock_is_open(d()->root)) {
    drush_log(dt('REBUILD/RELOCK/SKIP the lock left vendor/drush open in @root, so nothing site-local Drush compiled is unreadable yet; the lock that closes it rebuilds the sites', array('@root' => d()->root)), 'warning');
    return;
  }
  if (function_exists('_provision_drupal_rebuild_platform_sites')) {
    _provision_drupal_rebuild_platform_sites(d()->root);
  }
  else {
    drush_log(dt('REBUILD/RELOCK/UNAVAILABLE the lock closed an earlier Unlock window in @root, but the platform rebuild is not loaded; each site keeps its container until its next Verify', array('@root' => d()->root)), 'warning');
  }
}

/**
 * Whether the site-local Drush lock on $root is open right now.
 *
 * Read from the vendor/drush mode alone, before a lock changes it: anything
 * but the lock's 0400 means site-local Drush could run. No vendor/drush at all
 * means it could not, so nothing it compiles can be left behind.
 */
function _provision_drush_local_lock_is_open($root) {
  $drush = _provision_first_existing(array(
    $root . '/vendor/drush',
    $root . '/../vendor/drush',
  ));
  if ($drush === '') {
    return FALSE;
  }
  // vendor/drush stays traversable under the lock where Composer's autoloader
  // loads a file from it (see _provision_drush_in_autoload_files()), so there
  // the console Input directory says whether site-local Drush could run.
  if (_provision_drush_in_autoload_files($root)) {
    $inp = _provision_first_existing(array(
      $root . '/vendor/symfony/console/Input',
      $root . '/../vendor/symfony/console/Input',
    ));
    return ($inp !== '' && (fileperms($inp) & 0777) !== 0400);
  }
  return ((fileperms($drush) & 0777) !== 0400);
}

/**
 * Does Composer's autoloader load a file from inside vendor/drush?
 *
 * Drush 15 declares an autoload "files" entry (src/Doctor/autoload_file.php),
 * and Composer's generated loader requires every such file on each load of
 * vendor/autoload.php, with no check that it can be read. At the lock's 0400,
 * which no account can traverse, that require is a fatal error in every web
 * request of every site on the platform, in every Drush 8 bootstrap of them
 * and in core's own dr. So such a codebase keeps vendor/drush traversable
 * when locked. Its site-local Drush still cannot run at rest: Drush 15 runs
 * only under core's dr, a console application, and the lock closes the
 * console Input and Style directories as before.
 *
 * Read from vendor/composer/autoload_files.php, which Composer writes beside
 * the loader and which names each file by its $vendorDir path; the vendor
 * directory is the one the lock itself works on (the platform root's own,
 * else the one above it). Must remain PHP 5.6 compatible (legacy servers).
 *
 * @param string $root
 *   The platform root (d()->root).
 *
 * @return bool
 *   TRUE when a file inside vendor/drush is in that list.
 */
function _provision_drush_in_autoload_files($root) {
  $vendor = _provision_first_existing(array(
    $root . '/vendor/composer',
    $root . '/../vendor/composer',
  ));
  if ($vendor === '' || !is_readable($vendor . '/autoload_files.php')) {
    return FALSE;
  }
  $list = @file_get_contents($vendor . '/autoload_files.php');
  return ($list !== FALSE && strpos($list, "\$vendorDir . '/drush/") !== FALSE);
}

/**
 * Open a vendor/drush an earlier lock closed under a Drush 15, before a root bootstrap.
 *
 * Drush 8's bootstrap of a platform root loads vendor/autoload.php, which on
 * such a codebase requires a file inside vendor/drush. A lock from before
 * _provision_drush_in_autoload_files() left that folder at 0400, so the
 * bootstrap dies before any task reaches the lock, and only a chmod by hand
 * would bring the platform's sites back. Verify, Lock and Unlock Local Drush
 * and Install call this just before they bootstrap the root, so one Verify
 * repairs such a platform. A codebase without the entry is never touched.
 * Must remain PHP 5.6 compatible (legacy servers).
 *
 * @param string $root
 *   The platform root about to be bootstrapped.
 */
function _provision_drush_autoload_heal($root) {
  if (empty($root) || !_provision_drush_in_autoload_files($root)) {
    return;
  }
  $drush = _provision_first_existing(array(
    $root . '/vendor/drush',
    $root . '/../vendor/drush',
  ));
  if ($drush === '' || (fileperms($drush) & 0500) === 0500) {
    return;
  }
  $mode = _provision_open_mode($drush);
  if (@chmod($drush, $mode)) {
    drush_log(dt('LOCK/DRUSH/AUTOLOAD @path was closed by an earlier lock while Composer loads a file from it on every request, which stops every site of the platform; it is open again', array('@path' => $drush)), 'warning');
  }
  else {
    drush_log(dt('LOCK/DRUSH/AUTOLOAD @path is closed while Composer loads a file from it on every request, so every site of the platform fails, and this task could not open it: its owner can, with chmod @mode', array('@path' => $drush, '@mode' => sprintf('%04o', $mode))), 'error');
  }
}

/**
 * Unlock Site-Local Drush And Symfony/Console etc
 * in the Aegir tasks like updatedb.
 */
/**
 * The mode the site-local Drush window gives what it opens: the vendor/drush
 * and Symfony Console folders, Drush's drush.php and launcher, and Composer's
 * vendor/bin/dr. Group write only where the folder really sits in a tenant
 * codebase (~/static): a built-in platform's group holds the account's SFTP
 * and client logins, which must never change code the backend user runs. A
 * folder is judged by itself, a file by the folder it sits in, links
 * followed (a vendor/ link into a built-in platform's takes its mode).
 * Must remain PHP 5.6 compatible (legacy servers).
 */
function _provision_open_mode($path) {
  $dir = realpath(is_dir($path) ? $path : dirname($path));
  return ($dir !== FALSE && preg_match('#/static/#', $dir . '/')) ? 0775 : 0755;
}

function provision_unlock_drush_local_vnd() {

  if (provision_file()->exists(d()->root)->status() &&
    !preg_match("/\/aegir\/distro\//i", d()->root) &&
    !preg_match("/\/var\/aegir\//i", d()->root)) {

    // Only a window this task opens counts as its own; one an earlier task
    // left open stays foreign however many unlocks run over it.
    if (!_provision_drush_local_lock_is_open(d()->root)) {
      _provision_drush_local_unlocked_here(d()->root, TRUE);
    }

    $dru_vnd_drush_local = d()->root . '/vendor/drush';
    $dru_vnd_drush_above = d()->root . '/../vendor/drush';
    $dru_vnd_symf_con_inp_loc = d()->root . '/vendor/symfony/console/Input';
    $dru_vnd_symf_con_inp_abo = d()->root . '/../vendor/symfony/console/Input';
    $dru_vnd_symf_con_sty_loc = d()->root . '/vendor/symfony/console/Style';
    $dru_vnd_symf_con_sty_abo = d()->root . '/../vendor/symfony/console/Style';

    $bin_vnd_drush_local = d()->root . '/vendor/bin/drush';
    $bin_vnd_drush_above = d()->root . '/../vendor/bin/drush';
    $dru_dru_dru_php_local = d()->root . '/vendor/drush/drush/drush.php';
    $dru_dru_dru_php_above = d()->root . '/../vendor/drush/drush/drush.php';
    $dru_dru_drush_local = d()->root . '/vendor/drush/drush/drush';
    $dru_dru_drush_above = d()->root . '/../vendor/drush/drush/drush';
    // Composer's proxy for core's dr (Drupal 11.5 and newer, Drush 15): the
    // shell's dr runs it by its path, as vdrush runs drush.php, and the
    // shell runs only a file that may be executed. The docroot's own vendor/,
    // else the one above it when the docroot has none, as the permission pass
    // walks them. Everything this window opens takes the mode of the tree it
    // really sits in (_provision_open_mode()).
    $bin_vnd_dr_local = d()->root . '/vendor/bin/dr';
    $bin_vnd_dr_above = d()->root . '/../vendor/bin/dr';
    $bin_vnd_dr_upok = !file_exists(d()->root . '/vendor');

    if (provision_file()->exists($dru_vnd_drush_local)->status()) {
      provision_file()->chmod($dru_vnd_drush_local, _provision_open_mode($dru_vnd_drush_local))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_drush_above)->status()) {
      provision_file()->chmod($dru_vnd_drush_above, _provision_open_mode($dru_vnd_drush_above))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_vnd_symf_con_inp_loc)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_inp_loc, _provision_open_mode($dru_vnd_symf_con_inp_loc))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_symf_con_inp_abo)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_inp_abo, _provision_open_mode($dru_vnd_symf_con_inp_abo))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_vnd_symf_con_sty_loc)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_sty_loc, _provision_open_mode($dru_vnd_symf_con_sty_loc))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_symf_con_sty_abo)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_sty_abo, _provision_open_mode($dru_vnd_symf_con_sty_abo))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($bin_vnd_drush_local)->status()) {
      provision_file()->unlink($bin_vnd_drush_local)
      ->succeed('Removed Problematic vendor/bin/drush in provision_unlock_drush_local_vnd')
      ->fail('Could not remove problematic vendor/bin/drush in provision_unlock_drush_local_vnd');
    }
    if (provision_file()->exists($bin_vnd_drush_above)->status()) {
      provision_file()->unlink($bin_vnd_drush_above)
      ->succeed('Removed Problematic vendor/bin/drush in provision_unlock_drush_local_vnd')
      ->fail('Could not remove problematic vendor/bin/drush in provision_unlock_drush_local_vnd');
    }

    if (provision_file()->exists($dru_dru_dru_php_local)->status()) {
      provision_file()->chmod($dru_dru_dru_php_local, _provision_open_mode($dru_dru_dru_php_local))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_dru_dru_php_above)->status()) {
      provision_file()->chmod($dru_dru_dru_php_above, _provision_open_mode($dru_dru_dru_php_above))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_dru_drush_local)->status()) {
      provision_file()->chmod($dru_dru_drush_local, _provision_open_mode($dru_dru_drush_local))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_dru_drush_above)->status()) {
      provision_file()->chmod($dru_dru_drush_above, _provision_open_mode($dru_dru_drush_above))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (is_file($bin_vnd_dr_local) && !is_link($bin_vnd_dr_local)) {
      provision_file()->chmod($bin_vnd_dr_local, _provision_open_mode($bin_vnd_dr_local))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    elseif ($bin_vnd_dr_upok && is_file($bin_vnd_dr_above) && !is_link($bin_vnd_dr_above)) {
      provision_file()->chmod($bin_vnd_dr_above, _provision_open_mode($bin_vnd_dr_above))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_vnd_symf_con_inp_loc)->status()) {
      if (!_provision_codebase_has_drush(d()->root)) {
        _provision_require_site_local_drush(d()->root, d()->root);
      }
    }
    elseif (provision_file()->exists($dru_vnd_symf_con_inp_abo)->status()) {
      if (!_provision_codebase_has_drush(d()->root . "/../")) {
        _provision_require_site_local_drush(d()->root . "/../", d()->root);
      }
    }

    if (drush_drupal_major_version() >= 10) {

      $this_user = provision_current_user();

      // The genuine psr/log first, in place and judged by content: the
      // site-local Drush this window exists for cannot start against the
      // de-typed overlay. Unconditional: the restore reads the pristine copy
      // beside the package (or reinstalls it), never the account's Drush 8
      // template the lock copies from. When it fails the patches stay on,
      // the codebase is reported and the caller must not run that Drush
      // (see _provision_psr_log_restore()).
      if (!_provision_psr_log_restore(d()->root)) {
        return FALSE;
      }

      // D10 has no validator patch and only D10 a leftover name, but both are
      // concatenated into the paths below; define them so a pass does not log
      // an undefined-variable notice (the apply sites are gated first).
      $validator_patch_fname = '';
      $core_patch_leftover = '';
      if (drush_drupal_major_version() == 10) {
        $core_patch_fname = "drupal-ten-aegir-core-01.patch";
        $console_patch_fname = "drupal-ten-aegir-console-02.patch";
        $core_patch_leftover = "drupal-ten-aegir-01.patch";
      }
      elseif (drush_drupal_major_version() == 11 || drush_drupal_major_version() == 12) {
        // Drupal 12 takes the three eleven patches as they are.
        $core_patch_fname = "drupal-eleven-aegir-core-01.patch";
        $console_patch_fname = "drupal-eleven-aegir-console-02.patch";
        $validator_patch_fname = "drupal-eleven-aegir-validator-03.patch";
        // An early Drupal 11 still ships this test module and takes the ten
        // core patch, which no Drupal 12 takes.
        if (drush_drupal_major_version() == 11) {
          $first_eleven_test = "core/modules/language/tests/language_test/language_test.module";
          $patchCoreTest = d()->root . '/' . $first_eleven_test;
          if (provision_file()->exists($patchCoreTest)->status()) {
            $core_patch_fname = "drupal-ten-aegir-core-01.patch";
          }
        }
      }

      if ($this_user == 'aegir' ) {
        $patchCoreTpl = '/var/aegir/patches/' . $core_patch_fname;
        $patchConsoleTpl = '/var/aegir/patches/' . $console_patch_fname;
        $patchValidatorTpl = '/var/aegir/patches/' . $validator_patch_fname;
      }
      else {
        $patchCoreTpl = '/data/conf/patches/' . $core_patch_fname;
        $patchConsoleTpl = '/data/conf/patches/' . $console_patch_fname;
        $patchValidatorTpl = '/data/conf/patches/' . $validator_patch_fname;
      }

      $patchCoreFile = d()->root . '/' . $core_patch_fname;
      $patchConsoleFile = d()->root . '/' . $console_patch_fname;
      $patchValidatorFile = d()->root . '/' . $validator_patch_fname;
      $patchLeftoverFile = d()->root . '/' . $core_patch_leftover;

      if (provision_file()->exists($patchLeftoverFile)->status()) {
        provision_file()->unlink($patchLeftoverFile);
      }

      provision_check_codebase_status();

      $commandConsole = sprintf('patch -d ' . d()->symfonyDir . ' -R -p1 < ' . $patchConsoleTpl);
      $commandValidator = sprintf('patch -d ' . d()->root . ' -R -p1 < ' . $patchValidatorTpl);
      $commandConsoleDry = sprintf('patch --dry-run -d ' . d()->symfonyDir . ' -R -p1 < ' . $patchConsoleTpl);
      $commandValidatorDry = sprintf('patch --dry-run -d ' . d()->root . ' -R -p1 < ' . $patchValidatorTpl);

      drush_log(dt('CORE/PATCH/IF4 --@isCorePatched-- in @webRoot', array('@isCorePatched' => d()->isCorePatched, '@webRoot' => d()->root)), 'info');
      drush_log(dt('CONSOLE/PATCH/IF4 --@isConsolePatched-- in @symfonyDir', array('@isConsolePatched' => d()->isConsolePatched, '@symfonyDir' => d()->symfonyDir)), 'info');
      drush_log(dt('VALIDATOR/PATCH/IF4 --@isValidatorPatched-- in @webRoot', array('@isValidatorPatched' => d()->isValidatorPatched, '@webRoot' => d()->root)), 'info');

      // Only the files that read de-typed, each from its own part of the
      // template: a tree an older patch de-typed in part reverts as well.
      if (isset($core_patch_fname) && provision_file()->exists($patchCoreTpl)->status() && !d()->isCoreStock) {
        _provision_core_patch_files(d()->root, $patchCoreTpl, TRUE);
      }

      if (isset($console_patch_fname) && provision_file()->exists($patchConsoleTpl)->status() && d()->isConsolePatched && !drush_shell_exec($commandConsoleDry)) {
        drush_set_error('PROVISION_CONSOLE_PATCH_REVERT_DRYRUN_FAILED', dt('Console patch would not revert cleanly in @symfonyDir; skipping to avoid a partial revert.', array('@symfonyDir' => d()->symfonyDir)));
      }
      elseif (isset($console_patch_fname) && provision_file()->exists($patchConsoleTpl)->status() && d()->isConsolePatched) {
        drush_log(dt('CONSOLE/PATCH/REVERT @patchConsoleTpl in @symfonyDir', array('@patchConsoleTpl' => $patchConsoleTpl, '@symfonyDir' => d()->symfonyDir)), 'info');
        $success = drush_shell_exec($commandConsole);
        $result = drush_shell_exec_output();
        foreach ($result as $index => $line) {
          if (!$success) { // Log the entire error as a warning.
              $line_status = 'warning';
          }
          else { // Only log the last line as success.
              $line_status = $index+1 == count($result) ? 'success' : 'notice';
          }
          drush_log($line, $line_status);
        }
      }

      if ((drush_drupal_major_version() == 11 || drush_drupal_major_version() == 12) && isset($validator_patch_fname) && provision_file()->exists($patchValidatorTpl)->status() && d()->isValidatorPatched && !drush_shell_exec($commandValidatorDry)) {
        drush_set_error('PROVISION_VALIDATOR_PATCH_REVERT_DRYRUN_FAILED', dt('Validator patch would not revert cleanly in @webRoot; skipping to avoid a partial revert.', array('@webRoot' => d()->root)));
      }
      elseif ((drush_drupal_major_version() == 11 || drush_drupal_major_version() == 12) && isset($validator_patch_fname) && provision_file()->exists($patchValidatorTpl)->status() && d()->isValidatorPatched) {
        drush_log(dt('VALIDATOR/PATCH/REVERT @patchValidatorTpl in @webRoot', array('@patchValidatorTpl' => $patchValidatorTpl, '@webRoot' => d()->root)), 'info');
        $success = drush_shell_exec($commandValidator);
        $result = drush_shell_exec_output();
        foreach ($result as $index => $line) {
          if (!$success) { // Log the entire error as a warning.
              $line_status = 'warning';
          }
          else { // Only log the last line as success.
              $line_status = $index+1 == count($result) ? 'success' : 'notice';
          }
          drush_log($line, $line_status);
        }
      }

      // Core reads stock on disk again: the copies the lock kept for the web
      // go, so a later update of core can never meet stale ones.
      provision_check_codebase_status();
      if (d()->isCoreStock) {
        _provision_core_logger_stock_drop(d()->root);
      }
    }
  }
  else {
    drush_log(dt('Site-Local Drush Unlock skipped in provision_unlock_drush_local_vnd because unexpected type has been detected @type', array('@type' => d()->type)), 'info');
  }
  return TRUE;
}

/**
 * Unlock Site-Local Drush And Symfony/Console etc
 * in the Aegir post-task procedure.
 */
function provision_unlock_some_vnd() {

  if (provision_file()->exists(d()->root)->status() &&
    !preg_match("/\/aegir\/distro\//i", d()->root) &&
    !preg_match("/\/var\/aegir\//i", d()->root)) {

    drush_log(dt('Drupal root reported in provision_unlock_some_vnd: !vendor', array('!vendor' => d()->root)), 'message');
    // Only a window this task opens counts as its own; one an earlier task
    // left open stays foreign however many unlocks run over it.
    if (!_provision_drush_local_lock_is_open(d()->root)) {
      _provision_drush_local_unlocked_here(d()->root, TRUE);
    }

    // Fix ownership first
    $success = drush_shell_exec("sudo --non-interactive /usr/local/bin/fix-drupal-platform-ownership.sh --root=%s --script-user=%s --web-group=%s", d()->root, d()->server->script_user, d()->server->web_group);

    $dru_vnd_drush_local = d()->root . '/vendor/drush';
    $dru_vnd_drush_above = d()->root . '/../vendor/drush';
    $dru_vnd_symf_con_inp_loc = d()->root . '/vendor/symfony/console/Input';
    $dru_vnd_symf_con_inp_abo = d()->root . '/../vendor/symfony/console/Input';
    $dru_vnd_symf_con_sty_loc = d()->root . '/vendor/symfony/console/Style';
    $dru_vnd_symf_con_sty_abo = d()->root . '/../vendor/symfony/console/Style';

    if (provision_file()->exists($dru_vnd_drush_local)->status()) {
      provision_file()->chmod($dru_vnd_drush_local, _provision_open_mode($dru_vnd_drush_local))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_drush_above)->status()) {
      provision_file()->chmod($dru_vnd_drush_above, _provision_open_mode($dru_vnd_drush_above))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_vnd_symf_con_inp_loc)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_inp_loc, _provision_open_mode($dru_vnd_symf_con_inp_loc))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_symf_con_inp_abo)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_inp_abo, _provision_open_mode($dru_vnd_symf_con_inp_abo))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_vnd_symf_con_sty_loc)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_sty_loc, 0700)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
      _provision_recursive_delete($dru_vnd_symf_con_sty_loc);
    }
    if (provision_file()->exists($dru_vnd_symf_con_sty_abo)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_sty_abo, 0700)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
      _provision_recursive_delete($dru_vnd_symf_con_sty_abo);
    }
  }
}

/**
 * Unlock Site-Local Drush Only
 * in the Aegir post-task procedure.
 */
function provision_unlock_drush_only() {

  if (provision_file()->exists(d()->root)->status() &&
    !preg_match("/\/aegir\/distro\//i", d()->root) &&
    !preg_match("/\/var\/aegir\//i", d()->root)) {

    drush_log(dt('Drupal root reported in provision_unlock_drush_only: !vendor', array('!vendor' => d()->root)), 'message');
    // Only a window this task opens counts as its own; one an earlier task
    // left open stays foreign however many unlocks run over it.
    if (!_provision_drush_local_lock_is_open(d()->root)) {
      _provision_drush_local_unlocked_here(d()->root, TRUE);
    }

    // Fix ownership first
    $success = drush_shell_exec("sudo --non-interactive /usr/local/bin/fix-drupal-platform-ownership.sh --root=%s --script-user=%s --web-group=%s", d()->root, d()->server->script_user, d()->server->web_group);

    $dru_vnd_drush_local = d()->root . '/vendor/drush';
    $dru_vnd_drush_above = d()->root . '/../vendor/drush';

    if (provision_file()->exists($dru_vnd_drush_local)->status()) {
      provision_file()->chmod($dru_vnd_drush_local, _provision_open_mode($dru_vnd_drush_local))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_drush_above)->status()) {
      provision_file()->chmod($dru_vnd_drush_above, _provision_open_mode($dru_vnd_drush_above))
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
  }
}

/**
 * Ask again, at a platform's Verify, for the Drush a locked Drupal 12 lacks.
 *
 * The require of a missing Drush sits in the unlock and the lock, and a Verify
 * locks only what is not locked. A Drupal 12 platform locked without a Drush,
 * as every one verified before the require could resolve there was, would
 * never be asked again by its Verify. Called only where the lock is not
 * needed, so a Verify asks once: here or in that lock.
 *
 * What rules the require out is asked first, while the platform is closed.
 * Then the window is the one Unlock and Lock Local Drush open and close, with
 * the require in the unlock and the start check after it, and the lock follows
 * whatever came of them. Drupal 12 alone: every other major stays as it is.
 * Must remain PHP 5.6 compatible (legacy servers).
 *
 * @param string $root
 *   The platform root (d()->root), its codebase status read.
 *
 * @return bool|null
 *   Whether the codebase has a Drush now; NULL when it was not asked for.
 */
function _provision_verify_missing_drush($root) {
  if (drush_drupal_major_version() != 12) {
    return NULL;
  }
  // The codebase root, as the lock and the unlock find it.
  if (is_dir($root . '/vendor/symfony/console/Input')) {
    $approot = $root;
  }
  elseif (is_dir($root . '/../vendor/symfony/console/Input')) {
    $approot = $root . '/../';
  }
  else {
    return NULL;
  }
  if (_provision_codebase_has_drush($approot)) {
    return NULL;
  }
  if (_provision_require_drush_composer($approot, $root) === '') {
    return FALSE;
  }
  drush_log(dt('EARLY/VERIFY/LOCAL/DRUSH/UNLOCK with provision_unlock_drush_local_vnd (this platform was locked without a site-local Drush)'), 'info');
  if (provision_unlock_drush_local_vnd()) {
    _provision_site_local_drush_note_dead($root);
  }
  drush_log(dt('EARLY/VERIFY/LOCAL/DRUSH/LOCK with provision_lock_drush_local_vnd'), 'info');
  provision_lock_drush_local_vnd();
  return _provision_codebase_has_drush($approot);
}

/**
 * Lock Site-Local Drush And Symfony/Console etc
 * to avoid conflicts with Aegir own drush version.
 */
function provision_lock_drush_local_vnd() {

  if (provision_file()->exists(d()->root)->status() &&
    !preg_match("/\/aegir\/distro\//i", d()->root) &&
    !preg_match("/\/var\/aegir\//i", d()->root)) {

    drush_log(dt('Drupal root reported in provision_lock_drush_local_vnd: !vendor', array('!vendor' => d()->root)), 'message');

    // Read before anything below changes the modes: is this lock closing a
    // window an earlier task left open? See _provision_drush_local_unlocked_here().
    $unlocked_here = _provision_drush_local_unlocked_here(d()->root);
    $closes_foreign_window = _provision_drush_local_lock_is_open(d()->root)
      && !_provision_drush_local_unlocked_here(d()->root, FALSE, TRUE);

    // Fix ownership first
    $success = drush_shell_exec("sudo --non-interactive /usr/local/bin/fix-drupal-platform-ownership.sh --root=%s --script-user=%s --web-group=%s", d()->root, d()->server->script_user, d()->server->web_group);

    $dru_vnd_drush_local = d()->root . '/vendor/drush';
    $dru_vnd_drush_above = d()->root . '/../vendor/drush';
    $dru_vnd_symf_con_inp_loc = d()->root . '/vendor/symfony/console/Input';
    $dru_vnd_symf_con_inp_abo = d()->root . '/../vendor/symfony/console/Input';
    $dru_vnd_symf_con_sty_loc = d()->root . '/vendor/symfony/console/Style';
    $dru_vnd_symf_con_sty_abo = d()->root . '/../vendor/symfony/console/Style';

    $dru_dru_dru_php_local = d()->root . '/vendor/drush/drush/drush.php';
    $dru_dru_dru_php_above = d()->root . '/../vendor/drush/drush/drush.php';

    // On Drupal 12 the unlock of this same task asked for a missing Drush
    // already: the lock that closes its window does not ask a second time.
    $asked_here = ($unlocked_here && drush_drupal_major_version() == 12);
    if (provision_file()->exists($dru_vnd_symf_con_inp_loc)->status()) {
      if (!$asked_here && !_provision_codebase_has_drush(d()->root)) {
        _provision_require_site_local_drush(d()->root, d()->root);
      }
    }
    elseif (provision_file()->exists($dru_vnd_symf_con_inp_abo)->status()) {
      if (!$asked_here && !_provision_codebase_has_drush(d()->root . "/../")) {
        _provision_require_site_local_drush(d()->root . "/../", d()->root);
      }
    }

    // The last moment this platform's own Drush can be run before the lock
    // closes it. When this process did not open the window (a codebase's
    // first lock, the lock after an Unlock Local Drush task) and the tree is
    // open and stock, a Drush that is there and cannot start is said now: a
    // window a task opened itself ran that Drush and reported on it, and a
    // lock that finds the platform closed checks nothing.
    if (!$unlocked_here) {
      _provision_site_local_drush_note_dead(d()->root);
    }

    // Where Composer's autoloader loads a file from vendor/drush (Drush 15),
    // a vendor/drush at 0400 is a fatal error in every request of every site
    // here: it stays traversable, and one an older lock closed is opened to
    // the unlock's mode (_provision_open_mode()). The console directories
    // below still close.
    $drush_autoloaded = _provision_drush_in_autoload_files(d()->root);
    foreach (array($dru_vnd_drush_local, $dru_vnd_drush_above) as $dru_vnd_drush_dir) {
      if (!provision_file()->exists($dru_vnd_drush_dir)->status()) {
        continue;
      }
      if (!$drush_autoloaded) {
        provision_file()->chmod($dru_vnd_drush_dir, 0400)
        ->succeed('Changed permissions of <code>@path</code> to @perm')
        ->fail('Could not change permissions of <code>@path</code> to @perm');
      }
      elseif ((fileperms($dru_vnd_drush_dir) & 0500) !== 0500) {
        drush_log(dt('LOCK/DRUSH/AUTOLOAD Composer loads a file from @path on every request, so the lock opens it again', array('@path' => $dru_vnd_drush_dir)), 'info');
        provision_file()->chmod($dru_vnd_drush_dir, _provision_open_mode($dru_vnd_drush_dir))
        ->succeed('Changed permissions of <code>@path</code> to @perm')
        ->fail('Could not change permissions of <code>@path</code> to @perm');
      }
      else {
        drush_log(dt('LOCK/DRUSH/AUTOLOAD Composer loads a file from @path on every request, so the lock keeps it open; the console directories close', array('@path' => $dru_vnd_drush_dir)), 'info');
      }
    }

    if (provision_file()->exists($dru_vnd_symf_con_inp_loc)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_inp_loc, 0400)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_symf_con_inp_abo)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_inp_abo, 0400)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (provision_file()->exists($dru_vnd_symf_con_sty_loc)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_sty_loc, 0400)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }
    if (provision_file()->exists($dru_vnd_symf_con_sty_abo)->status()) {
      provision_file()->chmod($dru_vnd_symf_con_sty_abo, 0400)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
    }

    if (drush_drupal_major_version() >= 10) {

      $this_user = provision_current_user();

      // D10 has no validator patch and only D10 a leftover name, but both are
      // concatenated into the paths below; define them so a pass does not log
      // an undefined-variable notice (the apply sites are gated first).
      $validator_patch_fname = '';
      $core_patch_leftover = '';
      if (drush_drupal_major_version() == 10) {
        $core_patch_fname = "drupal-ten-aegir-core-01.patch";
        $console_patch_fname = "drupal-ten-aegir-console-02.patch";
        $core_patch_leftover = "drupal-ten-aegir-01.patch";
      }
      elseif (drush_drupal_major_version() == 11 || drush_drupal_major_version() == 12) {
        // Drupal 12 takes the three eleven patches as they are.
        $core_patch_fname = "drupal-eleven-aegir-core-01.patch";
        $console_patch_fname = "drupal-eleven-aegir-console-02.patch";
        $validator_patch_fname = "drupal-eleven-aegir-validator-03.patch";
        // An early Drupal 11 still ships this test module and takes the ten
        // core patch, which no Drupal 12 takes.
        if (drush_drupal_major_version() == 11) {
          $first_eleven_test = "core/modules/language/tests/language_test/language_test.module";
          $patchCoreTest = d()->root . '/' . $first_eleven_test;
          if (provision_file()->exists($patchCoreTest)->status()) {
            $core_patch_fname = "drupal-ten-aegir-core-01.patch";
          }
        }
      }

      if ($this_user == 'aegir' ) {
        $patchCoreTpl = '/var/aegir/patches/' . $core_patch_fname;
        $patchConsoleTpl = '/var/aegir/patches/' . $console_patch_fname;
        $patchValidatorTpl = '/var/aegir/patches/' . $validator_patch_fname;
      }
      else {
        $patchCoreTpl = '/data/conf/patches/' . $core_patch_fname;
        $patchConsoleTpl = '/data/conf/patches/' . $console_patch_fname;
        $patchValidatorTpl = '/data/conf/patches/' . $validator_patch_fname;
      }

      // Where every Drush 8 on the box binds the typed psr/log, the codebase
      // keeps its genuine psr/log and stock core logger files, and a tree an
      // earlier lock de-typed gets both back (see
      // _provision_lock_stock_regime()). The core files must be able to come
      // off the patch before the package goes back: a typed psr/log under
      // de-typed core is a codebase the web cannot serve. A tree in the
      // de-typed form the settings.php block serves from the stock copies is
      // converted by the swap (see _provision_lock_stock_swap()), and only
      // once no served site can still have the tree's de-typed files in
      // PHP-FPM's opcache (see _provision_lock_stock_defer()): until then it
      // reads 'typed-deferred' and takes the de-typed lock below, the stock
      // copies built when it has none. A de-typed tree whose copies no lock
      // could build reaches this point without them: it is refused, and the
      // de-typed lock below tries the build once more. A tree already half
      // stock, which the block does not serve, is converted in place. A step
      // refused leaves the tree to the de-typed lock below, as before, and
      // the tree is noted below so that later tasks read it locked so.
      $typed_drush = _provision_lock_keeps_stock(d()->root);
      $typed_refused = FALSE;
      $typed_nocopies = FALSE;
      $typed_swap = $typed_drush && isset($core_patch_fname) && _provision_lock_tree_detyped(d()->root);
      if ($typed_drush && isset($core_patch_fname) && !_provision_core_patch_files(d()->root, $patchCoreTpl, TRUE, TRUE)) {
        drush_log(dt('PSR/LOG the core logger files in @root would not come off the core patch @tpl cleanly, so this lock keeps the psr/log copy and the patch although every Drush 8 here binds the typed psr/log', array('@root' => d()->root, '@tpl' => $patchCoreTpl)), 'advisory');
        $typed_refused = TRUE;
      }
      elseif ($typed_swap && !_provision_core_logger_stock_ok(d()->root)) {
        drush_log(dt('PSR/LOG @root has no stock copies of its core logger files at @dir to serve the web while it is converted, and an earlier lock could not build them for this tree (see the CORE/STOCK lines), so this lock keeps the psr/log copy and the core logger patch and tries to build them again', array('@root' => d()->root, '@dir' => _provision_core_logger_stock_dir(d()->root))), 'advisory');
        $typed_refused = TRUE;
        $typed_nocopies = TRUE;
      }
      elseif ($typed_swap && !_provision_lock_stock_swap(d()->root, $patchCoreTpl)) {
        $typed_refused = TRUE;
      }
      elseif ($typed_drush && !$typed_swap && !_provision_psr_log_restore(d()->root)) {
        drush_log(dt('PSR/LOG the genuine psr/log could not be put back in @root (see the PSR/LOG lines above), so this lock keeps the psr/log copy and the core logger patch', array('@root' => d()->root)), 'advisory');
        $typed_refused = TRUE;
      }
      $stock_dir = _provision_core_logger_stock_dir(d()->root);
      if ($typed_refused) {
        $typed_drush = FALSE;
        if ($stock_dir !== '') {
          @file_put_contents($stock_dir . '.refused', _provision_lock_stock_tree_mark(d()->root) . "\n");
        }
      }
      elseif ($typed_drush && $stock_dir !== '' && is_file($stock_dir . '.refused')) {
        @unlink($stock_dir . '.refused');
      }

      // A major with no patch arm here takes the chmod-only lock: the overlay
      // without the core patch is a codebase the web cannot serve.
      if (!$typed_drush && isset($core_patch_fname)) {
        if ($this_user == 'aegir' ) {
          $psr_tpl = '/var/aegir/drush/vendor/psr/log/Psr/Log';
        }
        else {
          $psr_tpl = '/data/disk/' . $this_user . '/tools/drush/vendor/psr/log/Psr/Log';
        }

        // The overlay in place, judged by content, with the pristine copy kept
        // beside the package for the unlock (see _provision_psr_log_overlay()).
        // Without it the patches must not go on: de-typed core over a typed
        // psr/log is a codebase the web cannot serve, the stock one still is.
        // A missing Drush 8 template is one of the ways the overlay cannot land
        // (the helper says so), not a reason to skip it and patch anyway.
        if (!_provision_psr_log_overlay(d()->root, $psr_tpl)) {
          // vendor/drush is already at 0400 here: the sites still need their
          // rebuild, in the stock state this aborted lock leaves.
          _provision_drush_local_relock_rebuild($closes_foreign_window);
          return drush_set_error('PROVISION_PSR_LOG_OVERLAY_FAILED', dt('Lock aborted before the Aegir patches: the psr/log overlay could not be applied in @root (see the PSR/LOG lines above); the codebase keeps its stock files', array('@root' => d()->root)));
        }
      }

      $patchCoreFile = d()->root . '/' . $core_patch_fname;
      $patchConsoleFile = d()->root . '/' . $console_patch_fname;
      $patchValidatorFile = d()->root . '/' . $validator_patch_fname;
      $patchLeftoverFile = d()->root . '/' . $core_patch_leftover;

      if (provision_file()->exists($patchLeftoverFile)->status()) {
        provision_file()->unlink($patchLeftoverFile);
      }

      provision_check_codebase_status();

      if ($typed_drush) {
        // The core logger files back to stock, each from its own part of the
        // template; then the copies kept for the web go, as on the unlock.
        if (isset($core_patch_fname) && provision_file()->exists($patchCoreTpl)->status() && !d()->isCoreStock) {
          _provision_core_patch_files(d()->root, $patchCoreTpl, TRUE);
          provision_check_codebase_status();
        }
        if (d()->isCoreStock) {
          _provision_core_logger_stock_drop(d()->root);
        }
      }
      // The stock copies of the core logger files, which each site's
      // settings.php serves the web from while the tree is de-typed (see
      // _provision_core_logger_stock_keep()): taken before the patch goes
      // on, or rebuilt from the patched files when an earlier lock left
      // none or core has moved on since.
      elseif (isset($core_patch_fname) && (!d()->isCorePatched || !_provision_core_logger_stock_ok(d()->root))) {
        _provision_core_logger_stock_keep(d()->root, $patchCoreTpl);
      }

      $commandConsole = sprintf('patch -d ' . d()->symfonyDir . ' -p1 < ' . $patchConsoleTpl);
      $commandValidator = sprintf('patch -d ' . d()->root . ' -p1 < ' . $patchValidatorTpl);
      $commandConsoleDry = sprintf('patch --dry-run -d ' . d()->symfonyDir . ' -p1 < ' . $patchConsoleTpl);
      $commandValidatorDry = sprintf('patch --dry-run -d ' . d()->root . ' -p1 < ' . $patchValidatorTpl);

      // Contributed *.drush.inc files stay in place. The BOA Drush 8 extension
      // filter denies them for backend identities at discovery time, so a
      // command file the backend cannot load cannot break a task either.

      drush_log(dt('CORE/PATCH/IF1 --@isCorePatched-- in @webRoot', array('@isCorePatched' => d()->isCorePatched, '@webRoot' => d()->root)), 'info');
      drush_log(dt('CONSOLE/PATCH/IF1 --@isConsolePatched-- in @symfonyDir', array('@isConsolePatched' => d()->isConsolePatched, '@symfonyDir' => d()->symfonyDir)), 'info');
      drush_log(dt('VALIDATOR/PATCH/IF1 --@isValidatorPatched-- in @webRoot', array('@isValidatorPatched' => d()->isValidatorPatched, '@webRoot' => d()->root)), 'info');

      // Only the files that still read stock, each from its own part of the
      // template: a tree an older patch de-typed in part is finished here.
      // Once all four read de-typed the next lock run keeps their stock
      // copies (_provision_core_logger_stock_due() reads it as 'partial').
      if (!$typed_drush && isset($core_patch_fname) && provision_file()->exists($patchCoreTpl)->status() && !d()->isCorePatched) {
        _provision_core_patch_files(d()->root, $patchCoreTpl, FALSE);
      }
      if (provision_file()->exists($patchCoreFile)->status()) {
        provision_file()->unlink($patchCoreFile);
      }

      if (isset($console_patch_fname) && provision_file()->exists($patchConsoleTpl)->status() && !d()->isConsolePatched && !drush_shell_exec($commandConsoleDry)) {
        drush_set_error('PROVISION_CONSOLE_PATCH_DRYRUN_FAILED', dt('Console patch would not apply cleanly in @symfonyDir; skipping to avoid a partial patch.', array('@symfonyDir' => d()->symfonyDir)));
      }
      elseif (isset($console_patch_fname) && provision_file()->exists($patchConsoleTpl)->status() && !d()->isConsolePatched) {
        drush_log(dt('CONSOLE/PATCH/APPLY @patchConsoleTpl in @symfonyDir', array('@patchConsoleTpl' => $patchConsoleTpl, '@symfonyDir' => d()->symfonyDir)), 'info');
        $success = drush_shell_exec($commandConsole);
        $result = drush_shell_exec_output();
        foreach ($result as $index => $line) {
          if (!$success) { // Log the entire error as a warning.
            $line_status = 'warning';
          }
          else { // Only log the last line as success.
            $line_status = $index+1 == count($result) ? 'success' : 'notice';
          }
          drush_log($line, $line_status);
        }
      }
      if (provision_file()->exists($patchConsoleFile)->status()) {
        provision_file()->unlink($patchConsoleFile);
      }

      // Drupal 11.0 ships no package_manager, so there is nothing for the
      // validator patch to change there and its dry run can only fail.
      $validator_target = is_file(d()->root . '/core/modules/package_manager/src/Validator/DiskSpaceValidator.php');
      if ((drush_drupal_major_version() == 11 || drush_drupal_major_version() == 12) && $validator_target && isset($validator_patch_fname) && provision_file()->exists($patchValidatorTpl)->status() && !d()->isValidatorPatched && !drush_shell_exec($commandValidatorDry)) {
        drush_set_error('PROVISION_VALIDATOR_PATCH_DRYRUN_FAILED', dt('Validator patch would not apply cleanly in @webRoot; skipping to avoid a partial patch.', array('@webRoot' => d()->root)));
      }
      elseif ((drush_drupal_major_version() == 11 || drush_drupal_major_version() == 12) && $validator_target && isset($validator_patch_fname) && provision_file()->exists($patchValidatorTpl)->status() && !d()->isValidatorPatched) {
        drush_log(dt('VALIDATOR/PATCH/APPLY @patchValidatorTpl in @webRoot', array('@patchValidatorTpl' => $patchValidatorTpl, '@webRoot' => d()->root)), 'info');
        $success = drush_shell_exec($commandValidator);
        $result = drush_shell_exec_output();
        foreach ($result as $index => $line) {
          if (!$success) { // Log the entire error as a warning.
              $line_status = 'warning';
          }
          else { // Only log the last line as success.
              $line_status = $index+1 == count($result) ? 'success' : 'notice';
          }
          drush_log($line, $line_status);
        }
      }

      // The note of a refused tree describes it as this lock leaves it. A
      // tree refused for want of stock copies is not noted once this lock
      // has built them, or left a tree a later lock can build them for: the
      // gate then converts it at a later task.
      if ($typed_refused && $stock_dir !== '') {
        if ($typed_nocopies && (_provision_core_logger_stock_ok(d()->root) || _provision_core_logger_stock_due(d()->root))) {
          @unlink($stock_dir . '.refused');
          drush_log(dt('PSR/LOG @root is not noted refused: its stock copies are in place now, or a later lock can build them', array('@root' => d()->root)), 'info');
        }
        else {
          @file_put_contents($stock_dir . '.refused', _provision_lock_stock_tree_mark(d()->root) . "\n");
        }
      }
    }

    // The last container write after a window an earlier task opened: every
    // Drupal 8+ site of the platform gets core's own rebuild, in the locked
    // (and on 10+ patched) state the web now serves.
    _provision_drush_local_relock_rebuild($closes_foreign_window);
  }
  return TRUE;
}

/**
 * Add platform root auto-discovery to avoid confusing
 * Composer based D8+ codebase root with Drupal real root.
 */
function provision_auto_fix_platform_root($isroot) {

  $test_root_index = $isroot . '/index.php';
  $test_root_docroot = $isroot . '/docroot/index.php';
  $test_root_html = $isroot . '/html/index.php';
  $test_root_web = $isroot . '/web/index.php';

  if (!provision_file()->exists($test_root_index)->status()) {
    drush_log(dt("Platform path needs correction, running auto-discovery.."), 'notice');
    if (provision_file()->exists($test_root_docroot)->status()) {
      drush_log(dt("Platform real root index: @realroot", array('@realroot' => $test_root_docroot)), 'debug');
      $isroot = $isroot . '/docroot';
    }
    elseif (provision_file()->exists($test_root_html)->status()) {
      drush_log(dt("Platform real root index: @realroot", array('@realroot' => $test_root_html)), 'debug');
      $isroot = $isroot . '/html';
    }
    elseif (provision_file()->exists($test_root_web)->status()) {
      drush_log(dt("Platform real root index: @realroot", array('@realroot' => $test_root_web)), 'debug');
      $isroot = $isroot . '/web';
    }
  }
  return $isroot;
}

/**
 * Whether a Grav or Textpattern vhost leaves the migration's 503 gate to PHP.
 *
 * BOA's /data/conf/global/global-http-off.php runs the rule Drupal and
 * Backdrop sites follow: a gate file counts only in a control folder that is
 * the account's own, which nginx cannot judge (it tests a path, never its
 * owner). The vhost leaves the gate to it only for an Octopus account's site
 * (the rule covers /data/disk/<account> alone), only while that file is
 * there, and only when $hook_file, the file the site's PHP loads first,
 * includes it: the Grav setup file such a vhost names, or a Textpattern
 * site's private/config.php ($new_ok: one not written yet counts, as this
 * provision writes it with the include, but only in a folder this process
 * can search). Otherwise the vhost keeps nginx's path test.
 */
function provision_http_off_in_php($aegir_root, $hook_file, $new_ok = FALSE) {
  $gate = '/data/conf/global/global-http-off.php';
  if (!preg_match('#^/data/disk/[a-z0-9-]+$#', (string) $aegir_root)
    || !@is_file($gate) || @is_link($gate)) {
    return FALSE;
  }
  if (!@file_exists($hook_file) && !@is_link($hook_file)) {
    // A folder (or a link at its name) this process cannot search hides a
    // file that is there; only a folder not made yet is new.
    $dir = dirname($hook_file);
    if (@file_exists($dir) || @is_link($dir)) {
      return $new_ok && @is_dir($dir) && @is_executable($dir);
    }
    return $new_ok;
  }
  if (!@is_file($hook_file) || @is_link($hook_file)) {
    return FALSE;
  }
  $body = @file_get_contents($hook_file, FALSE, NULL, 0, 1048576);
  return is_string($body) && strpos($body, $gate) !== FALSE;
}

/**
 * The Composer project root a platform Delete removes with the docroot.
 *
 * A Composer build keeps vendor/ and composer.lock beside its docroot, and
 * that project root is the platform's code too: the Delete removes it whole.
 * Never a directory of the account's own layout (its home, static/, distro/,
 * platforms/, static/platforms/), never one outside the account or reached
 * through a link, never the directory holding a docroot that is its own
 * project root, never one that holds another codebase beside this docroot,
 * which a recursive delete would take with it, and never one another
 * registered platform's root lies in.
 *
 * @return
 *   The project root's real path, or FALSE.
 */
function _provision_platform_composer_parent($root) {
  $parent = dirname($root);
  if (!is_dir($parent . '/vendor') || !is_file($parent . '/composer.lock')) {
    return FALSE;
  }
  // A docroot with its own lock or a real vendor/ is the project root itself
  // (a legacy-project or tarball layout): what holds it is a container,
  // never this platform's code.
  if ((is_file($root . '/composer.lock') && !is_link($root . '/composer.lock'))
    || (is_dir($root . '/vendor') && !is_link($root . '/vendor'))) {
    return FALSE;
  }
  // Reached through a link, the delete would unlink only the link and leave
  // the real tree behind, opened by the helper below.
  if (is_link($parent)) {
    drush_log(dt('DELETE/PARENT/KEPT @parent is a link: only the platform docroot is deleted', array('@parent' => $parent)), 'warning');
    return FALSE;
  }
  $aegir_root = d('@server_master')->aegir_root;
  $base = empty($aegir_root) ? FALSE : realpath($aegir_root);
  $real = realpath($parent);
  if ($base === FALSE || $real === FALSE || strpos($real . '/', $base . '/') !== 0) {
    return FALSE;
  }
  if (_provision_path_is_account_dir($real)) {
    drush_log(dt('DELETE/PARENT/KEPT @parent is a directory of the account itself: only the platform docroot is deleted', array('@parent' => $parent)), 'warning');
    return FALSE;
  }
  // vendor-bin/ holds the project's own Composer tools (bamarni's plugin).
  if (_provision_dir_holds_codebase($real, array(basename($root), 'vendor', 'vendor-bin'), 3, realpath($root))) {
    drush_log(dt('DELETE/PARENT/KEPT @parent holds another codebase, or a directory the backend user cannot read, beside @doc: only the platform docroot is deleted', array('@parent' => $parent, '@doc' => basename($root))), 'warning');
    return FALSE;
  }
  $other = _provision_platform_registered_in($real);
  if ($other !== FALSE) {
    drush_log(dt('DELETE/PARENT/KEPT @parent also holds the root or the repository of @other: only the platform docroot is deleted', array('@parent' => $parent, '@other' => $other)), 'warning');
    return FALSE;
  }
  $site = _provision_platform_foreign_site_in($real);
  if ($site !== FALSE) {
    drush_log(dt('DELETE/PARENT/KEPT @parent also holds the site @site, which is not on this platform: only the platform docroot is deleted', array('@parent' => $parent, '@site' => $site)), 'warning');
    return FALSE;
  }
  // The path every check above was made on: the later steps act on it.
  return $real;
}

/**
 * Whether a real path is a directory of the account's own layout, or holds
 * the account's home.
 *
 * clients/ holds the client logins' homes and aegir/ the account's own
 * control panel: a recursive delete must never reach either, nor any other
 * directory of the account's layout. A platform's folder is only ever below
 * them.
 */
function _provision_path_is_account_dir($real) {
  $aegir_root = d('@server_master')->aegir_root;
  $base = empty($aegir_root) ? FALSE : realpath($aegir_root);
  if ($base === FALSE) {
    return FALSE;
  }
  if (strpos($base . '/', rtrim($real, '/') . '/') === 0) {
    return TRUE;
  }
  foreach (array('/static', '/distro', '/platforms', '/static/platforms', '/clients', '/aegir', '/tools', '/config', '/backups', '/.drush', '/.tmp') as $sub) {
    if ($real === realpath($base . $sub)) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * Whether a directory holds a codebase: a Drupal or Backdrop docroot
 * (index.php beside core/ or includes/) or an installed Composer vendor/,
 * at most $depth levels down, never through a link. Top-level entries
 * named in $skip are passed over, and so is the directory whose real path
 * is $doc (the platform's own docroot, reached through a link). A directory
 * that cannot be listed counts as holding one: what is in it is unknown.
 */
function _provision_dir_holds_codebase($dir, $skip, $depth, $doc = FALSE) {
  $d = @dir($dir);
  if (empty($d)) {
    return TRUE;
  }
  $found = FALSE;
  while (!$found && ($entry = $d->read()) !== FALSE) {
    if ($entry == '.' || $entry == '..' || in_array($entry, $skip, TRUE)) {
      continue;
    }
    $path = $dir . '/' . $entry;
    if (is_link($path) || !is_dir($path)) {
      continue;
    }
    if ($doc !== FALSE && realpath($path) === $doc) {
      continue;
    }
    if (is_file($path . '/vendor/autoload.php')
      || (is_file($path . '/index.php') && (is_dir($path . '/core') || is_dir($path . '/includes')))) {
      $found = TRUE;
    }
    elseif ($depth > 1) {
      $found = _provision_dir_holds_codebase($path, array(), $depth - 1, $doc);
    }
  }
  $d->close();
  return $found;
}

/**
 * The name of another platform alias whose root, repository or project folder
 * lies in $real, or FALSE.
 *
 * Hosting does not stop two platforms naming one path, so a project root can
 * carry a second registration. One whose docroot is not on disk, because its
 * build failed or its branch no longer has it, still names its folders. This
 * platform's own alias is passed over by name (provision-save has removed it
 * already when the Delete asks).
 */
function _provision_platform_registered_in($real) {
  $own = ltrim((string) d()->name, '@') . '.alias.drushrc.php';
  $files = glob(drush_server_home() . '/.drush/platform_*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    if (basename($file) === $own) {
      continue;
    }
    $text = @file_get_contents($file);
    if (!is_string($text) || !preg_match_all("/'(?:root|repo_path|git_repository_path|composer_project_path|composer_git_path)' => '([^']+)'/", $text, $m)) {
      continue;
    }
    foreach ($m[1] as $path) {
      $other = _provision_path_web_group_real($path);
      if ($other !== FALSE && _provision_path_web_group_below($other, $real)) {
        return basename($file, '.alias.drushrc.php');
      }
    }
  }
  return FALSE;
}

/**
 * The name of a site in $real that is not on the platform being deleted, or
 * FALSE.
 *
 * A repository can hold more docroots than the platform's own. A site on one
 * of them that no platform alias names any more is found by its own alias, or
 * by the site folder with a settings.php it left there.
 */
function _provision_platform_foreign_site_in($real) {
  $own = _provision_platform_real_docroot(d()->root);
  $files = glob(drush_server_home() . '/.drush/*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    $text = @file_get_contents($file);
    if (!is_string($text) || strpos($text, "'context_type' => 'site'") === FALSE || !preg_match("/'root' => '([^']+)'/", $text, $m)) {
      continue;
    }
    $root = _provision_platform_real_docroot($m[1]);
    if ($root !== FALSE && $root !== $own && _provision_path_web_group_below($root, $real)) {
      return basename($file, '.alias.drushrc.php');
    }
  }
  foreach (array('', '/*', '/*/*') as $sub) {
    $files = glob(_provision_glob_quote($real) . $sub . '/sites/*/settings.php');
    foreach (is_array($files) ? $files : array() as $file) {
      $dir = dirname($file);
      if (basename($dir) !== 'default' && !is_link($dir) && realpath(dirname(dirname($dir))) !== $own) {
        return basename($dir);
      }
    }
  }
  return FALSE;
}

/**
 * The real path of the docroot a platform root serves, or FALSE.
 *
 * The order of provision_auto_fix_platform_root(), without its log lines.
 */
function _provision_platform_real_docroot($root) {
  $root = rtrim((string) $root, '/');
  if ($root === '') {
    return FALSE;
  }
  if (!is_file($root . '/index.php')) {
    foreach (array('docroot', 'html', 'web') as $sub) {
      if (is_file($root . '/' . $sub . '/index.php')) {
        $root .= '/' . $sub;
        break;
      }
    }
  }
  return realpath($root);
}

/**
 * The name of another platform alias serving this platform's docroot, or
 * FALSE.
 *
 * Two platforms can name one tree: the panel did not refuse a second path
 * before its form checked paths, and an import or a hand-saved alias still
 * can. Read once per platform, before its Delete removes the alias or moves
 * d()->root, so every Delete hook gets the same answer.
 */
function _provision_platform_twin() {
  static $twins = array();
  $name = ltrim((string) d()->name, '@');
  if (array_key_exists($name, $twins)) {
    return $twins[$name];
  }
  $twins[$name] = FALSE;
  $mine = _provision_platform_real_docroot(d()->root);
  if ($mine === FALSE) {
    return FALSE;
  }
  $files = glob(drush_server_home() . '/.drush/platform_*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    if (basename($file) === $name . '.alias.drushrc.php') {
      continue;
    }
    $text = @file_get_contents($file);
    if (!is_string($text) || !preg_match("/'root' => '([^']+)'/", $text, $m)) {
      continue;
    }
    if (_provision_platform_real_docroot($m[1]) === $mine) {
      $twins[$name] = basename($file, '.alias.drushrc.php');
      break;
    }
  }
  return $twins[$name];
}

/**
 * The sites whose alias names platform $name as theirs.
 */
function _provision_platform_named_by_sites($name) {
  $name = ltrim((string) $name, '@');
  $sites = array();
  $files = glob(drush_server_home() . '/.drush/*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    $text = @file_get_contents($file);
    if (!is_string($text) || strpos($text, "'context_type' => 'site'") === FALSE) {
      continue;
    }
    if (preg_match("/'platform' => '@?([^']+)'/", $text, $m) && $m[1] === $name) {
      $sites[] = basename($file, '.alias.drushrc.php');
    }
  }
  sort($sites);
  return $sites;
}

/**
 * Whether the platform's root holds no codebase Drush can bootstrap.
 *
 * Drush takes a root by its files, but a Composer build cut off in its
 * install has its docroot's autoload.php and core while the autoloader that
 * file requires is not there yet (Composer writes it last), and bootstrapping
 * such a root ends the process on the missing file.
 */
function _provision_platform_no_codebase() {
  $root = rtrim((string) d()->root, '/');
  return $root === '' || !drush_valid_root($root) || _provision_root_autoloader_missing($root);
}

/**
 * Whether a root's autoload.php requires a file that is not there.
 *
 * Read as text, never included. Only the form Drupal's scaffold writes,
 * a require of __DIR__ joined to a quoted path, is judged; any other form
 * reads as not missing, as before.
 */
function _provision_root_autoloader_missing($root) {
  $file = $root . '/autoload.php';
  if (!is_file($file) || !is_readable($file)) {
    return FALSE;
  }
  $text = @file_get_contents($file, FALSE, NULL, 0, 65536);
  $m = array();
  if (!is_string($text) || !preg_match('/\brequire(?:_once)?\s*\(?\s*__DIR__\s*\.\s*([\'"])([^\'"]+)\1/', $text, $m)) {
    return FALSE;
  }
  clearstatcache();
  return !is_file($root . $m[2]);
}

/**
 * Leave the disk alone on the Delete of a platform with no codebase.
 *
 * Whatever stands at such a root was never verified as this platform's code:
 * a mistyped Platform Path can name a folder that holds anything. Only the
 * record goes. hosting_git's and hosting_deploy's post-delete hooks remove a
 * repository or project folder that differs from the root, so those paths
 * are unset for this process, as on a platform deployed by neither. They are
 * kept in a context for a hook that can tell the leftover of its own
 * unfinished build from a folder that was there before.
 */
function _provision_platform_no_codebase_keep_disk() {
  $kept = array();
  foreach (array('repo_path', 'git_repository_path', 'composer_project_path', 'composer_git_path') as $property) {
    $path = d()->$property;
    if (is_string($path) && $path !== '') {
      $kept[$property] = $path;
    }
    d()->$property = NULL;
  }
  drush_set_context('PROVISION_NO_CODEBASE_DEPLOY_PATHS', $kept);
  drush_log(dt('DELETE/NO-CODEBASE only the record of @name goes: nothing at @root was verified as its code, so the backend deletes nothing on disk', array(
    '@name' => ltrim((string) d()->name, '@'),
    '@root' => (string) d()->root,
  )), 'info');
}

/**
 * The sites that stand in the way of the platform Delete.
 *
 * A root Drush can bootstrap is looked into as it always was. A root it
 * cannot, where a build failed or never ran or the tree is gone, holds no
 * codebase: asking for the bootstrap only set the error that failed the
 * Delete, so the record of a platform that never worked could not be
 * removed. There the sites are looked for by name and by path: one whose
 * alias names this platform, and a site folder with a settings.php left at
 * the root.
 *
 * @return array
 *   The sites found; empty when the Delete may go ahead.
 */
function _provision_platform_delete_sites() {
  static $said = array();
  if (drush_get_option('force', FALSE)) {
    return array();
  }
  $root = rtrim((string) d()->root, '/');
  if (!_provision_platform_no_codebase()) {
    $sites = drush_bootstrap(DRUSH_BOOTSTRAP_DRUPAL_ROOT) ? provision_drupal_find_sites() : array();
    return is_array($sites) ? $sites : array();
  }
  $sites = array();
  foreach (_provision_platform_named_by_sites(d()->name) as $site) {
    $sites[$site] = $site;
  }
  if ($root !== '') {
    $files = glob(_provision_glob_quote($root) . '/sites/*/settings.php');
    foreach (is_array($files) ? $files : array() as $file) {
      $dir = dirname($file);
      if (basename($dir) !== 'default' && !is_link($dir)) {
        $sites[basename($dir)] = $file;
      }
    }
  }
  $name = ltrim((string) d()->name, '@');
  if (empty($said[$name])) {
    $said[$name] = TRUE;
    drush_log(dt('DELETE/NO-CODEBASE @root holds no codebase to load: sites were looked for by alias and by folder, @count found@sites', array(
      '@root' => $root,
      '@count' => count($sites),
      '@sites' => empty($sites) ? '' : ' (' . implode(', ', array_keys($sites)) . ')',
    )), 'info');
  }
  return $sites;
}

/**
 * Refuse a platform Delete, naming the site folders that stand in its way.
 *
 * A site folder whose record is gone from the control panel is invisible
 * there, so the names are what tells which folder holds the platform: a copy
 * an interrupted clone or migrate left behind, or a site whose record alone
 * was removed, stays on the server until it is removed there.
 *
 * @param array $sites
 *   The sites found, keyed by their folder name under sites/.
 */
function _provision_platform_delete_sites_error($sites) {
  $names = is_array($sites) ? array_keys($sites) : array();
  sort($names);
  drush_set_error('PROVISION_PLATFORM_HAS_SITES', dt('Existing sites were found on this platform: @sites. These sites will need to be deleted before this platform can be deleted.', array(
    '@sites' => $names ? implode(', ', $names) : '?',
  )));
}

/**
 * Keep a deploy folder of the platform being deleted that something else on
 * the account uses.
 *
 * hosting_git's and hosting_deploy's post-delete hooks remove a platform's
 * repository or Composer project folder when it differs from the root. The
 * folder is typed on the form and may have been there before the platform.
 * One that also holds another registered platform's root or repository, or a
 * site, is theirs too; one of the account's own layout, or one a repository
 * was to be cloned into that is none, is not this platform's. Unset its path
 * for this process, as on a platform deployed by neither, so the hooks pass
 * it over.
 */
function _provision_platform_keep_held_deploy_paths() {
  // Where nothing was built the Delete keeps the disk by itself, and a deploy
  // hook may still remove the leftover of its own cut-off build.
  $docroot = _provision_platform_real_docroot(d()->root);
  $built = $docroot !== FALSE && is_file($docroot . '/index.php');
  // A path equal to the stored root counts too: the hooks compare it with the
  // root the Delete serves (its docroot/, html/ or web/ when the folder has
  // no index.php), and then remove the whole folder.
  foreach (array('repo_path', 'git_repository_path', 'composer_project_path', 'composer_git_path') as $property) {
    $path = d()->$property;
    if (!is_string($path) || $path === '') {
      continue;
    }
    $real = realpath($path);
    if ($real === FALSE) {
      continue;
    }
    $why = '';
    if (_provision_path_is_account_dir($real)) {
      $why = dt('is a directory of the account itself');
    }
    elseif (($other = _provision_platform_registered_in($real)) !== FALSE) {
      $why = dt('also holds the root or the repository of @other', array('@other' => $other));
    }
    elseif (($site = _provision_platform_foreign_site_in($real)) !== FALSE) {
      $why = dt('also holds the site @site, which is not on this platform', array('@site' => $site));
    }
    elseif ($built && $property !== 'composer_project_path' && !file_exists($real . '/.git')) {
      $why = dt('is not a Git repository, so no clone made it');
    }
    if ($why !== '') {
      drush_log(dt('DELETE/DEPLOY/KEPT @path @why: it is not removed as a deploy folder', array('@path' => $path, '@why' => $why)), 'warning');
      d()->$property = NULL;
    }
  }
}

/**
 * Delete only the record of a platform another platform shares a tree with.
 *
 * The validate hook has refused already when sites name this platform. The
 * alias goes; the tree, the shared platform data file and the other
 * platform's vhost stay. Returns TRUE when it handled the Delete.
 */
function _provision_platform_delete_record_only() {
  static $done = array();
  if (d()->type !== 'platform' || _provision_platform_twin() === FALSE) {
    return FALSE;
  }
  $name = ltrim((string) d()->name, '@');
  if (empty($done[$name])) {
    $done[$name] = TRUE;
    drush_invoke_process('@none', 'provision-save', array(d()->name), array('delete' => TRUE));
  }
  return TRUE;
}

/**
 * Let the backend user remove a Composer project root under static/.
 *
 * What the account's shell logins made in the project root (composer.json,
 * composer.lock, the directory itself and any other they added) stays
 * theirs through every Verify, which hands over only the docroot's code and
 * vendor/. A directory left 0755 there (a shell session before the limited
 * shell carried umask 002, rsync -a, scp -p) keeps the backend user that
 * runs the Delete from unlinking anything in it: the Delete then empties
 * web/ and vendor/ and stops. The permissions helper's --app-root leg gives
 * those directories the group write static/ carries for the account (02775),
 * as the logins' umask would have. An older helper refuses the argument, and
 * this one a root it leaves as it is, both with a non-zero status: the
 * Delete then goes on as before, and the notice carries the helper's own
 * last line, its reason (drush_shell_exec() captures its error output too).
 */
function _provision_platform_parent_writable($parent) {
  $aegir_root = d('@server_master')->aegir_root;
  $static = empty($aegir_root) ? FALSE : realpath($aegir_root . '/static');
  $real = realpath($parent);
  if ($static === FALSE || $real === FALSE || strpos($real, $static . '/') !== 0) {
    return;
  }
  if (drush_shell_exec('sudo --non-interactive /usr/local/bin/fix-drupal-platform-permissions.sh --root=%s --app-root', d()->root)) {
    drush_log(dt('DELETE/PARENT/OPEN @parent: group write set for the Delete', array('@parent' => $parent)), 'info');
  }
  else {
    // The reason is the helper's last Notice or Error line, else its last
    // line (sudo's own refusal). Names the account chose can be in it: only
    // printable ASCII goes on, since a byte that is not UTF-8 would keep the
    // backend from encoding the task's result.
    $said = array_values(array_filter(array_map('trim', (array) drush_shell_exec_output()), 'strlen'));
    $why = '';
    foreach (array_reverse($said) as $line) {
      if (preg_match('/^(Notice|Error):/', $line)) {
        $why = $line;
        break;
      }
    }
    if ($why === '' && !empty($said)) {
      $why = end($said);
    }
    // substr() of '' is FALSE on PHP 5.6: only a line that is there is cut.
    if ($why === '') {
      $why = dt('no reason given');
    }
    else {
      $why = substr(preg_replace('/[^\x20-\x7E]/', '?', $why), 0, 300);
    }
    drush_log(dt('DELETE/PARENT/AS-IS @parent: the permissions helper did not open it (@why); a directory there the backend user cannot write stays', array('@parent' => $parent, '@why' => $why)), 'notice');
  }
}

/**
 * A path glob() matches only as itself.
 *
 * A platform or site path can carry a folder name the account chose, and a
 * [, ], *, ? or backslash in it is a pattern to glob(): a site scan then
 * counts another folder's sites, or none of its own, and a Delete it guards
 * goes ahead over live sites. Escaped, they match only themselves.
 */
function _provision_glob_quote($path) {
  return addcslashes($path, '\\*?[]');
}

/**
 * The directory holding a plain platform's docroot, or FALSE.
 *
 * A plain platform (no vendor/ or composer.lock beside its docroot, as one
 * uploaded or unpacked into static/platforms/<name>) is removed by unlinking
 * its emptied docroot from that directory, which the account's logins made:
 * left 0755, the Delete removes the code and warns that the directory itself
 * could not go. _provision_platform_parent_writable() opens it the same way.
 * A holder with vendor/ or composer.lock is _provision_platform_composer_parent()'s
 * to judge, a link is never followed: a docroot that is itself a link has its
 * real holder elsewhere, which the helper would open instead of this one.
 */
function _provision_platform_plain_holder($root) {
  $holder = dirname($root);
  if (is_link($root) || is_link($holder) || file_exists($holder . '/vendor') || is_link($holder . '/vendor')
    || file_exists($holder . '/composer.lock') || is_link($holder . '/composer.lock')) {
    return FALSE;
  }
  return $holder;
}

/**
 * Determine if the currently acting context is the server's hostmaster site.
 *
 * @return
 *   Boolean TRUE if the current drush context is "@hostmaster".
 */
function provision_is_hostmaster_site() {
  // If the current root and URI matches "@hostmaster" root and URI, this is hostmaster.
  return d()->root == d('@hostmaster')->root && d()->uri == d('@hostmaster')->uri;
}

/**
 * return the FQDN of the machine or provided host
 *
 * this replicates hostname -f, which is not portable
 */
function provision_fqdn($host = NULL) {
  if (is_null($host)) {
    $host = php_uname('n');
  }
  return strtolower(gethostbyaddr(gethostbyname($host)));
}

/**
 * Retrieve a base_url for the currently active site.
 *
 * TODO: when we actually support HTTPS, do this correctly.
 */
function provision_get_base_url() {
  $base_url = 'http://' . d()->uri;

  $http_port = d()->server->http_port;
  if (!is_null($http_port) && ($http_port != 80)) {
    $base_url .= ':' . $http_port;
  }
  return $base_url;
}

/**
 * Save modified options to the drushrc.php file
 */
function provision_save_server_data() {
  if (!drush_get_error()) {
    $config = new Provision_Config_Drushrc_Server(d()->name);
    $config->write();
  }
}


function provision_save_site_data() {
  if (!drush_get_error()) {
    $config = new Provision_Config_Drushrc_Site(d()->name);
    $config->write();
    provision_drupal_push_site();
  }
}


/**
 * Save modified options to the drushrc.php file
 */
function provision_save_platform_data() {
  if (!drush_get_error()) {
    $config = new Provision_Config_Drushrc_Platform(d()->name);
    $config->write();
    provision_drupal_push_site();
  }
}


/**
 * @} End of "defgroup sitedata".
 */

/**
 * Remove files or directories, recursively
 *
 * This was taken from Drupal 7's file.inc, with slight modifications:
 *  * carry error codes along the way (returns TRUE only if all operations return TRUE)
 *  * remove any type of files encountered (not files and directories)
 *  * do not follow symlink directories
 *  * walk from inside each folder: a folder is entered by its name and only
 *    walked once the folder entered is the one lstat() read, so a link swapped
 *    in for a folder while the walk runs is never followed
 *
 * @see file_unmanaged_delete_recursive()
 */
function _provision_recursive_delete($path) {
  $ret = 1;
  clearstatcache();
  // is_dir() follows symlinks, so it can return true on a symlink
  if (is_dir($path) && !is_link($path)) {
    $home = getcwd();
    $abort = FALSE;
    // The walk finds its way back by the folder's full path.
    $base = ($path[0] != '/' && $home !== FALSE) ? $home . '/' . $path : $path;
    $top = _provision_recursive_delete_enter($path);
    if ($top !== FALSE) {
      $ret = _provision_recursive_delete_walk($base, $top, $abort);
    }
    if ($home === FALSE || !@chdir($home)) {
      @chdir(dirname($path));
    }

    $rm = provision_file()->rmdir($path)
      ->fail('Deleting @path directory failed.')
      ->status();

    $ret = $ret && $rm;
  }
  else {
    $rm = provision_file()->unlink($path)
      ->fail('Deleting @path file failed.')
      ->status();
    $ret = $ret && $rm;
  }
  return $ret;
}

/**
 * Enter the folder $target names, only as the folder lstat() reads there.
 *
 * @return
 *   The entered folder's stat() array, or FALSE when $target is no folder, it
 *   cannot be entered, or what was entered is not that folder (a link swapped
 *   in after the lstat(): the working folder is then wherever it led).
 */
function _provision_recursive_delete_enter($target) {
  clearstatcache();
  $want = @lstat($target);
  if ($want === FALSE || ($want['mode'] & 0170000) != 0040000) {
    return FALSE;
  }
  if (!@chdir($target)) {
    return FALSE;
  }
  clearstatcache();
  $here = @stat('.');
  if ($here === FALSE || $here['dev'] != $want['dev'] || $here['ino'] != $want['ino']) {
    return FALSE;
  }
  return $here;
}

/**
 * Whether the working folder is the folder $stat was read from.
 */
function _provision_recursive_delete_is_here($stat) {
  clearstatcache();
  $now = @stat('.');
  return $now !== FALSE && $now['dev'] == $stat['dev'] && $now['ino'] == $stat['ino'];
}

/**
 * Empty the working folder, $label being its path for the messages.
 *
 * Every entry is removed by its name in the working folder, never by a path
 * from the top, so no folder on the way can be swapped for a link. $abort is
 * set when the walk can no longer tell where it is; nothing more is removed.
 */
function _provision_recursive_delete_walk($label, $here, &$abort) {
  $ret = TRUE;
  $entries = @scandir('.');
  if ($entries === FALSE) {
    return $ret;
  }
  foreach ($entries as $entry) {
    if ($abort) {
      return FALSE;
    }
    if ($entry == '.' || $entry == '..') {
      continue;
    }
    $entry_label = $label . '/' . $entry;
    clearstatcache();
    $l = @lstat($entry);
    if ($l !== FALSE && ($l['mode'] & 0170000) == 0040000) {
      $in = _provision_recursive_delete_enter($entry);
      if ($in !== FALSE) {
        $ret = _provision_recursive_delete_walk($entry_label, $in, $abort) && $ret;
        if ($abort) {
          return FALSE;
        }
        @chdir('..');
      }
      // Back where this walk was, or stop: a refused or moved folder may
      // have left the working folder anywhere.
      if (!_provision_recursive_delete_is_here($here)) {
        if (!@chdir($label) || !_provision_recursive_delete_is_here($here)) {
          $abort = TRUE;
          drush_log(dt('Deleting @path directory failed.', array('@path' => $entry_label)), 'warning');
          return FALSE;
        }
      }
      $rm = @rmdir($entry);
      if (!$rm) {
        drush_log(dt('Deleting @path directory failed.', array('@path' => $entry_label)), 'warning');
      }
      $ret = $ret && $rm;
    }
    else {
      $rm = (is_file($entry) || is_link($entry)) ? @unlink($entry) : TRUE;
      if (!$rm) {
        drush_log(dt('Deleting @path file failed.', array('@path' => $entry_label)), 'warning');
      }
      $ret = $ret && $rm;
    }
  }
  return $ret;
}

/**
 * Convenience copy of Drupal 6's file_check_location()
 *
 * Check if a file is really located inside $directory. Should be used to make
 * sure a file specified is really located within the directory to prevent
 * exploits.
 *
 * @code
 *   // Returns FALSE:
 *   file_check_location('/www/example.com/files/../../../etc/passwd', '/www/example.com/files');
 * @endcode
 *
 * @param $source A string set to the file to check.
 * @param $directory A string where the file should be located.
 * @return 0 for invalid path or the real path of the source.
 *
 * @see file_check_location()
 */
function _provision_file_check_location($source, $directory = '') {
  $check = realpath($source);
  if ($check) {
    $source = $check;
  }
  else {
    // This file does not yet exist
    $source = realpath(dirname($source)) . '/' . basename($source);
  }
  $directory = realpath($directory);
  if ($directory && strpos($source, $directory) !== 0) {
    return 0;
  }
  return $source;
}


/**
 * Find the username of the current running procses
 *
 * This will return the username of the current running user (as seen
 * from posix_geteuid()) and should be used instead of
 * get_current_user() (which looks at the file owner instead).
 *
 * @see get_current_user()
 * @see posix_geteuid()
 *
 * @return
 *   String. The username.
 */
function provision_current_user() {
  return provision_posix_username(posix_geteuid());
}

/**
 * Check whether a user is a member of a group.
 *
 * @param user
 *   username or user id of user.
 * @param group
 *   groupname or group id of group.
 *
 * @return
 *   Boolean. True if user does belong to group,
 *   and FALSE if the user does not belong to the group, or either the user or group do not exist.
 */
function provision_user_in_group($user, $group) {
  // TODO: make these singletons with static variables for caching.
  $user = provision_posix_username($user);
  $group = provision_posix_groupname($group);
  if ($user && $group) {
    $info = posix_getgrnam($group);
    if (in_array($user, $info['members'])) {
      return TRUE;
    }
    // posix_getgrnam() lists supplementary members only: a user whose PRIMARY
    // group this is never appears there. On BOA an Octopus account carrying
    // its per-instance group has that group as the primary group of oN and
    // oN.ftp, so a chgrp to it would be refused as "not in group" and
    // silently skipped. Compare the primary gid as well.
    $pw = posix_getpwnam($user);
    if (is_array($pw) && isset($pw['gid']) && isset($info['gid']) && $pw['gid'] == $info['gid']) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * Return the valid system username for $user.
 *
 * @return
 *   Returns the username if found, otherwise returns FALSE
 */
function provision_posix_username($user) {
  // TODO: make these singletons with static variables for caching.
  // we do this both ways, so that the function returns NULL if no such user was found.
  if (is_numeric($user)) {
    $info = posix_getpwuid($user);
    $user = $info['name'];
  }
  else {
    $info = posix_getpwnam($user);
    $user = $info['name'];
  }
  return $user;
}

/**
 * Return the valid system groupname for $group.
 *
 * @return
 *   Returns the groupname if found, otherwise returns FALSE
 */
function provision_posix_groupname($group) {
  // TODO: make these singletons with static variables for caching.
  // we do this both ways, so that the function returns NULL if no such user was found.
  if (is_numeric($group)) {
    $info = posix_getgrgid($group);
    $group = isset($info['name']) ? $info['name'] : FALSE;
  }
  else {
    $info = posix_getgrnam($group);
    $group = isset($info['name']) ? $info['name'] : FALSE;
  }
  return $group;
}

/**
 * The group to give a path of a site: $group, or the box's shared web group
 * (_provision_default_web_group(), www-data on BOA) where $group is an
 * account's own web group (BOA's wg-<account>) and the path really lies
 * outside the account's own tree.
 *
 * The account's own web group goes when the account returns to the shared
 * one, and that return walks the account's own tree only: a path elsewhere
 * (a site on the shared /data/all trees, or in another account's tree) that
 * took the group would keep its number with no group behind it. Such a path
 * keeps the shared web group, and a caller that picks a mode only because
 * the group is an account's own web group keys that mode on this answer, so
 * the path keeps the modes the shared group gives it as well.
 *
 * Inside is where the path really is (realpath(); for a path not there yet,
 * its deepest part that exists, then the names below it) at or below the
 * account's home (aegir_root, resolved), at or below the account's store on
 * attached storage (_provision_path_web_group_store()), or at or below one
 * of the account's other places that return walks
 * (_provision_path_web_group_roots()). A path that cannot be resolved is
 * outside. Any other group is returned as it is.
 *
 * A caller that acts on a path where it resolved it gives that physical
 * path with $resolved: it is judged as it stands, no link on it resolved
 * again, so the group is decided for the very place the caller changes,
 * whatever is put on the way in between (provision_path_web_group_chgrp()
 * resolves, decides and changes so).
 *
 * @param $path
 *   The path, relative to the working directory or absolute.
 * @param $group
 *   The group the caller would give; NULL for the server's web_group.
 * @param $resolved
 *   TRUE when $path is a physical path the caller resolved and acts on
 *   there (realpath(), or the place a place rule judged): absolute, with no
 *   "." or ".." name; any other is outside.
 *
 * @return
 *   The group to give the path.
 */
function provision_path_web_group($path, $group = NULL, $resolved = FALSE) {
  if ($group === NULL) {
    $group = d('@server_master')->web_group;
  }
  if (strpos((string) $group, 'wg-') !== 0) {
    return $group;
  }
  $real = $resolved ? _provision_path_web_group_as_is($path) : _provision_path_web_group_real($path);
  if ($real !== FALSE) {
    $aegir_root = (string) d('@server_master')->aegir_root;
    $home = ($aegir_root === '') ? FALSE : realpath($aegir_root);
    if ($home !== FALSE && _provision_path_web_group_below($real, $home)) {
      return $group;
    }
    $store = _provision_path_web_group_store($aegir_root);
    if ($store !== '' && _provision_path_web_group_below($real, $store)) {
      return $group;
    }
    foreach (_provision_path_web_group_roots($aegir_root) as $top) {
      if (_provision_path_web_group_below($real, $top)) {
        return $group;
      }
    }
  }
  $shared = _provision_default_web_group();
  if (empty($shared) || strpos((string) $shared, 'wg-') === 0) {
    // A box with no shared web group: the caller's group, as before.
    return $group;
  }
  return $shared;
}

/**
 * Give $path the group provision_path_web_group() gives it, as
 * Provision_FileSystem::chgrp() gives a group (with $recursive, to all
 * below it too), the group decided for the very place it lands on.
 *
 * The directory the path's last name is in is resolved once (realpath()),
 * the group is decided on that physical directory and the name as they
 * stand, and the change is made there, by name in that directory entered
 * for real (Provision_FileSystem::chgrp_name_in()). A link put on the way
 * since the directory was resolved, or at the name, is never followed, so
 * a group decided for a place inside the account's tree never lands
 * outside it. A link at the name is left alone, as chgrp() leaves it.
 *
 * @param $path
 *   The path, relative to the working directory or absolute.
 * @param $group
 *   The group the caller would give; NULL for the server's web_group.
 * @param $recursive
 *   TRUE to descend into subdirectories.
 *
 * @return
 *   The Provision_FileSystem, for ->succeed() and ->fail().
 */
function provision_path_web_group_chgrp($path, $group = NULL, $recursive = FALSE) {
  $path = (string) $path;
  $at = $path;
  $name = basename($path);
  clearstatcache(TRUE);
  if ($name === '.' || $name === '..') {
    // The directory such a path names, by its own name in the one above.
    $at = realpath($path);
    $name = ($at === FALSE || $at === '/') ? '' : basename($at);
  }
  $dir = ($name === '') ? FALSE : realpath(dirname($at));
  if ($dir === FALSE) {
    return provision_file()->chgrp_name_in(NULL, $name, provision_path_web_group($path, $group), $recursive, $path);
  }
  $real = rtrim($dir, '/') . '/' . $name;
  return provision_file()->chgrp_name_in($dir, $name, provision_path_web_group($real, $group, TRUE), $recursive, $path);
}

/**
 * Where a path really is: realpath() of the path, or of its deepest part
 * that exists with the names below it added, FALSE when that cannot be
 * resolved (a dangling link on the way, a loop) or a missing name is "..".
 */
function _provision_path_web_group_real($path) {
  $path = (string) $path;
  $abs = (strpos($path, '/') === 0);
  $names = array();
  foreach (explode('/', $path) as $name) {
    if ($name !== '' && $name !== '.') {
      $names[] = $name;
    }
  }
  $rest = array();
  // The realpath cache too: a link re-pointed since this process last
  // resolved it must be judged where it leads now.
  clearstatcache(TRUE);
  while (TRUE) {
    $cur = ($abs ? '/' : '') . implode('/', $names);
    if ($cur === '') {
      $cur = '.';
    }
    if ($cur === '/' || $cur === '.' || file_exists($cur) || is_link($cur)) {
      break;
    }
    $name = array_pop($names);
    if ($name === '..') {
      return FALSE;
    }
    array_unshift($rest, $name);
  }
  $real = realpath($cur);
  if ($real === FALSE) {
    return FALSE;
  }
  if ($rest) {
    $real = rtrim($real, '/') . '/' . implode('/', $rest);
  }
  return $real;
}

/**
 * A physical path a caller resolved, as it stands: the path with runs of
 * slashes made one, FALSE when it is not absolute or has a "." or ".."
 * name (no place a caller acts on).
 */
function _provision_path_web_group_as_is($path) {
  $path = preg_replace('#/+#', '/', (string) $path);
  if (strpos($path, '/') !== 0 || preg_match('#/\.\.?(/|$)#', $path)) {
    return FALSE;
  }
  return ($path === '/') ? $path : rtrim($path, '/');
}

/**
 * Whether the resolved path $real is $top or lies below it.
 */
function _provision_path_web_group_below($real, $top) {
  $top = rtrim((string) $top, '/');
  return $real === $top || strpos($real, $top . '/') === 0;
}

/**
 * The resolved path of an account's store on attached storage, as the web
 * group conversion takes it: <mount>/files/<account>/static/files, where
 * <mount> is the one real mount point right below /mnt
 * (_provision_path_web_group_mnt()) with no directory named files or static
 * in it, and the store a real directory reached with no link on the way
 * below the mount point (its real path is the mount point's own
 * files/<account>/static/files, as BOA's autosymlink takes the store) and
 * owned by root or by the account (migratefs keeps a moved store's owner,
 * root's for a store BOA made in the account's home). Never the
 * tenant-writable link at ~/static/files. '' for the master, or when there
 * is none.
 *
 * @param $aegir_root
 *   The account's home, /data/disk/<account> or /var/aegir.
 */
function _provision_path_web_group_store($aegir_root) {
  if (!preg_match('#/data/disk/([a-z0-9][a-z0-9-]*)$#', rtrim((string) $aegir_root, '/'), $match)) {
    return '';
  }
  $acct = $match[1];
  $mnt = _provision_path_web_group_mnt();
  if ($mnt === '' || strpos($mnt, '/files/') !== FALSE || strpos($mnt, '/static/') !== FALSE) {
    return '';
  }
  $store = $mnt . '/files/' . $acct . '/static/files';
  clearstatcache(TRUE);
  if (!is_dir($store) || is_link($store)) {
    return '';
  }
  $real = realpath($store);
  $root = realpath($mnt);
  if ($real === FALSE || $root === FALSE || $real !== $root . '/files/' . $acct . '/static/files') {
    return '';
  }
  $owner = fileowner($store);
  if ($owner === FALSE) {
    return '';
  }
  if ($owner !== 0 && (!is_array(posix_getpwuid($owner)) || provision_posix_username($owner) !== $acct)) {
    return '';
  }
  return $real;
}

/**
 * The one real mount point right below /mnt, as BOA's own tools take it
 * (naming-agnostic): a directory there listed as a mount point, itself or
 * where it leads (mountpoint -q follows a final link), or on another device
 * than /mnt; '' when there is none or more than one. Read once a process
 * for each mount table and directory.
 *
 * @param $mounts
 *   The mount table to read; NULL for /proc/self/mounts.
 * @param $mnt
 *   The directory whose children are looked at; NULL for /mnt.
 */
function _provision_path_web_group_mnt($mounts = NULL, $mnt = NULL) {
  static $found = array();
  if ($mounts === NULL) {
    $mounts = '/proc/self/mounts';
  }
  if ($mnt === NULL) {
    $mnt = '/mnt';
  }
  $key = $mounts . "\n" . $mnt;
  if (isset($found[$key])) {
    return $found[$key];
  }
  $found[$key] = '';
  $base = @lstat($mnt);
  if ($base === FALSE) {
    return '';
  }
  $mounted = array();
  $table = @file($mounts);
  if (is_array($table)) {
    foreach ($table as $line) {
      $fields = explode(' ', $line);
      if (isset($fields[1])) {
        // The table writes a space, a tab, a newline and a backslash in a
        // mount point as an octal escape.
        $point = preg_replace_callback('#\\\\([0-7]{3})#', function ($m) {
          return chr(octdec($m[1]));
        }, $fields[1]);
        $mounted[$point] = TRUE;
      }
    }
  }
  $dirs = glob($mnt . '/*');
  $hits = array();
  foreach (is_array($dirs) ? $dirs : array() as $dir) {
    if (!is_dir($dir)) {
      continue;
    }
    $stat = @lstat($dir);
    $real = realpath($dir);
    if (isset($mounted[$dir]) || ($real !== FALSE && isset($mounted[$real]))
      || ($stat !== FALSE && $stat['dev'] != $base['dev'])) {
      $hits[] = $dir;
    }
  }
  if (count($hits) === 1) {
    $found[$key] = $hits[0];
  }
  return $found[$key];
}

/**
 * The account's other places the web group conversion walks as its own,
 * beside its home and its store, resolved: the main login's home
 * (/home/<account>.ftp), each sub-user's home (/home/<account>.<name>, a
 * login in the lshellg or ltd-shell group), the logins' Ruby gems and npm
 * trees (/opt/user/gems/<account> or <account>.<anything>, the same under
 * /opt/user/npm) and the account's PHP cache dir (/var/www/phpcache/
 * <account>), each of these four a real directory, as BOA's instgrp takes
 * them. The account's backend can verify a platform its login lays there
 * (a gems or npm tree is the login's own, in the account's group), so a
 * site's path there takes the account's own web group from a Verify as it
 * does from the conversion, and the return walks it. None for the master.
 *
 * @param $aegir_root
 *   The account's home, /data/disk/<account> or /var/aegir.
 */
function _provision_path_web_group_roots($aegir_root) {
  if (!preg_match('#/data/disk/([a-z0-9][a-z0-9-]*)$#', rtrim((string) $aegir_root, '/'), $match)) {
    return array();
  }
  $acct = $match[1];
  $home = '/home/';
  $gems = '/opt/user/gems/';
  $npm = '/opt/user/npm/';
  $cache = '/var/www/phpcache/';
  clearstatcache(TRUE);
  $tops = array();
  if (is_dir($home . $acct . '.ftp')) {
    $tops[] = $home . $acct . '.ftp';
  }
  $names = @scandir($home);
  foreach (is_array($names) ? $names : array() as $name) {
    if (preg_match('#^' . preg_quote($acct, '#') . '\.[a-z0-9]+(-dev)?$#', $name)
      && $name !== $acct . '.ftp' && substr($name, -4) !== '.web'
      && is_dir($home . $name) && _provision_path_web_group_login($name)) {
      $tops[] = $home . $name;
    }
  }
  foreach (array($gems, $npm, $cache) as $base) {
    $names = @scandir($base);
    foreach (is_array($names) ? $names : array() as $name) {
      if ($name !== $acct && ($base === $cache || strpos($name, $acct . '.') !== 0)) {
        continue;
      }
      if (is_dir($base . $name) && !is_link($base . $name)) {
        $tops[] = $base . $name;
      }
    }
  }
  $real = array();
  foreach ($tops as $top) {
    $res = realpath($top);
    if ($res !== FALSE) {
      $real[] = $res;
    }
  }
  return $real;
}

/**
 * Whether the user $name is a shell login of an account: one in the
 * lshellg or ltd-shell group, as its primary group or a supplementary one.
 */
function _provision_path_web_group_login($name) {
  $user = posix_getpwnam($name);
  if (!is_array($user)) {
    return FALSE;
  }
  foreach (array('lshellg', 'ltd-shell') as $group) {
    $info = posix_getgrnam($group);
    if (is_array($info) && ((int) $info['gid'] === (int) $user['gid']
      || in_array($name, isset($info['members']) ? (array) $info['members'] : array(), TRUE))) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * Generate a random password from the system's secure random source.
 *
 * The alphabet is Drupal core's user_password() one: no 0, O, I, 1 or l, and
 * nothing a settings file, an nginx parameter, SQL or a shell line would have
 * to quote. Every reader of a site's database password accepts these 57
 * characters, so they must stay the only ones. mt_rand() is not used: it is
 * not meant for secrets, and its whole output follows from one 32-bit seed.
 *
 * Every character is equally likely: a byte at or above the largest multiple
 * of 57 that fits in a byte is drawn again. The bytes come from random_bytes()
 * on PHP 7 and later, else from OpenSSL when it reports them strong, else from
 * /dev/urandom. With none of them it throws, which stops the task, rather than
 * make a password that can be guessed.
 *
 * The default of 32 characters (about 187 bits) stays inside every limit a
 * caller passes it through: bcrypt reads 72 bytes, Drupal's password field
 * takes 128 and the database broker 1024.
 */
function provision_password($length = 32) {
  $allowable_characters = 'abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789';
  $count = strlen($allowable_characters);
  $limit = 256 - (256 % $count);
  $length = (int) $length;
  $pass = '';
  while (strlen($pass) < $length) {
    // Eight bytes over what is left cover the ones drawn again, nearly always.
    $want = $length - strlen($pass) + 8;
    $bytes = FALSE;
    if (function_exists('random_bytes')) {
      try {
        $bytes = random_bytes($want);
      }
      catch (Exception $e) {
        $bytes = FALSE;
      }
    }
    if (!is_string($bytes) && function_exists('openssl_random_pseudo_bytes')) {
      $strong = FALSE;
      try {
        $bytes = openssl_random_pseudo_bytes($want, $strong);
      }
      catch (Exception $e) {
        $bytes = FALSE;
      }
      if ($strong !== TRUE) {
        $bytes = FALSE;
      }
    }
    if (!is_string($bytes)) {
      $fh = @fopen('/dev/urandom', 'rb');
      if ($fh !== FALSE) {
        $bytes = fread($fh, $want);
        fclose($fh);
      }
    }
    if (!is_string($bytes) || strlen($bytes) !== $want) {
      throw new Exception('provision_password: no secure random source (random_bytes, OpenSSL or /dev/urandom), no password made');
    }
    for ($i = 0; $i < $want && strlen($pass) < $length; $i++) {
      $byte = ord($bytes[$i]);
      if ($byte < $limit) {
        $pass .= $allowable_characters[$byte % $count];
      }
    }
  }
  return $pass;
}

/**
 * Read bytes from the system's secure random source, for a secret.
 *
 * The same sources as provision_password(), in its order: random_bytes() on
 * PHP 7 and later, else OpenSSL when it reports the bytes strong, else
 * /dev/urandom. With none of them it throws, which stops the task, rather
 * than make a secret that can be guessed. provision_password() keeps its own
 * copy of this, so that it stays whole where a test cuts it out alone.
 */
function provision_random_bytes($count) {
  $count = (int) $count;
  $bytes = FALSE;
  if (function_exists('random_bytes')) {
    try {
      $bytes = random_bytes($count);
    }
    catch (Exception $e) {
      $bytes = FALSE;
    }
  }
  if (!is_string($bytes) && function_exists('openssl_random_pseudo_bytes')) {
    $strong = FALSE;
    try {
      $bytes = openssl_random_pseudo_bytes($count, $strong);
    }
    catch (Exception $e) {
      $bytes = FALSE;
    }
    if ($strong !== TRUE) {
      $bytes = FALSE;
    }
  }
  if (!is_string($bytes)) {
    $fh = @fopen('/dev/urandom', 'rb');
    if ($fh !== FALSE) {
      $bytes = fread($fh, $count);
      fclose($fh);
    }
  }
  if ($count < 1 || !is_string($bytes) || strlen($bytes) !== $count) {
    throw new Exception('provision_random_bytes: no secure random source (random_bytes, OpenSSL or /dev/urandom)');
  }
  return $bytes;
}

/**
 * Run a shell command that carries secrets, without echoing them.
 *
 * drush_shell_exec() prints "Executing: <command>" to stderr on every verbose
 * or debug run, and task and upgrade logs keep that output, so a command with
 * a password in it must not go through it. This runs the command the way
 * drush_shell_exec() does, prints that line with each secret masked, and
 * leaves the output to drush_shell_exec_output() for the caller.
 *
 * @param string $command
 *   The complete command, secrets passed through escapeshellarg().
 * @param array $secrets
 *   The secret values as they appear before escaping.
 * @param string $cd
 *   Optional directory to run the command in.
 * @param int $exit_code
 *   Optional, set to the command's exit status (NULL on a simulated run).
 *
 * @return bool
 *   TRUE when the command exits 0.
 */
function provision_shell_exec_secret($command, $secrets, $cd = NULL, &$exit_code = NULL) {
  $exit_code = NULL;
  if ($cd !== NULL) {
    $command = 'cd ' . escapeshellarg($cd) . ' && ' . $command;
  }
  if (drush_get_context('DRUSH_VERBOSE') || drush_get_context('DRUSH_SIMULATE')) {
    drush_print('Executing: ' . provision_mask_secrets($command, $secrets), 0, STDERR);
  }
  if (drush_get_context('DRUSH_SIMULATE')) {
    return TRUE;
  }
  $output = array();
  $result = 0;
  exec($command . ' 2>&1', $output, $result);
  $exit_code = $result;
  if (function_exists('_drush_shell_exec_output_set')) {
    _drush_shell_exec_output_set($output);
  }
  if (drush_get_context('DRUSH_DEBUG')) {
    foreach ($output as $line) {
      drush_print(provision_mask_secrets($line, $secrets), 2);
    }
  }
  return ($result == 0);
}

/**
 * Mask secret values in a command line or message.
 *
 * Replaces each secret in its escapeshellarg() form first, then in its raw
 * form, so both a command line and a tool's own output are covered.
 */
function provision_mask_secrets($text, $secrets) {
  foreach ((array) $secrets as $secret) {
    $secret = (string) $secret;
    if ($secret === '') {
      continue;
    }
    $text = str_replace(escapeshellarg($secret), "'***'", $text);
    $text = str_replace($secret, '***', $text);
  }
  return $text;
}

/**
 * This is a helper function which changes deeply nested objects into arrays
 *
 * This helps get past the face that objects are not simple to work with, or
 * save in context files.
 *
 * This function 'misuses' a side effect of the json_decode function's second
 * parameter. As this is done in C, and the structures we are manipulating
 * aren't that large, it should be performant enough.
 */
function _scrub_object($input) {
  return json_decode(json_encode($input), TRUE);
}

/**
 * The account's shared fast-dump store and the lock that holds it.
 *
 * Every site of an Octopus account dumps into one store, backups/tmp_expim,
 * and the internal flow flag beside it is one file for the account too. A
 * flow dumps in one process and imports in another (a Migrate's deploy
 * child), so the store must stay that flow's from its dump to its import:
 * two tasks run beside each other (by hand, or past the task runner's lock)
 * once imported one site's database into another. Every touch of the store
 * or the flag therefore takes the account's store lock, an flock() on
 * backups/.tmp_expim.lock, held to the flow's last touch: a second flow
 * waits for the first to end.
 *
 * The lock belongs to the process that took it, and the lock file names
 * that process. A process it started (a deploy, a verify, any process below
 * it) works under its lock, the way a task run from inside a task's backend
 * works under the runner lock of hosting's task: it never waits on its own
 * ancestor. Each finished dump is marked with the flow's token: a dump of
 * another database is imported only into the flow that marked it, and a
 * backup or a deploy moves aside only the dump its own flow marked.
 *
 * Owners: 'flow' (the internal flag's flow, provision_internal_flag_set()),
 * 'dump' (a fast dump and the rotation of the same backup), 'import' (a
 * deploy's fast import and its rotation). The first one taken holds the
 * lock and only it releases it; a process exit releases it as well.
 */
function &_provision_expim_state() {
  static $state = array(
    'fp' => NULL,
    'token' => '',
    'owner' => '',
    'since' => '',
    'inside' => FALSE,
    'internal' => FALSE,
    'flagged' => FALSE,
  );
  return $state;
}

/**
 * The store, its lock, its mark and the internal flow flag.
 */
function provision_expim_paths() {
  $backup_path = d('@server_master')->backup_path;
  return array(
    'store' => $backup_path . '/tmp_expim',
    'lock' => $backup_path . '/.tmp_expim.lock',
    'mark' => $backup_path . '/.tmp_expim.flow',
    'flag' => $backup_path . '/.internal_backup_flag.pid',
  );
}

/**
 * The key=value lines of a lock or mark file, as an array.
 */
function _provision_expim_record($path) {
  $record = array();
  $text = @file_get_contents($path);
  if (!is_string($text)) {
    return $record;
  }
  foreach (explode("\n", $text) as $line) {
    $pos = strpos($line, '=');
    if ($pos) {
      $record[substr($line, 0, $pos)] = substr($line, $pos + 1);
    }
  }
  return $record;
}

/**
 * Whether $pid is an ancestor of this process (hosting's runner lock reads
 * the same chain).
 */
function _provision_expim_is_ancestor($pid) {
  $pid = (int) $pid;
  if ($pid <= 1) {
    return FALSE;
  }
  $p = (int) getmypid();
  for ($i = 0; $i < 64 && $p > 1; $i++) {
    $status = @file_get_contents('/proc/' . $p . '/status');
    if ($status === FALSE || !preg_match('/^PPid:\s*(\d+)/m', $status, $m)) {
      return FALSE;
    }
    $p = (int) $m[1];
    if ($p === $pid) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * The holder named in the lock file, for the waiting and refusal messages.
 */
function _provision_expim_holder_text($record) {
  if (empty($record['pid'])) {
    return dt('a task that is starting or ending');
  }
  return dt('process @pid (@command of @site, since @since)', array(
    '@pid' => $record['pid'],
    '@command' => empty($record['command']) ? '?' : $record['command'],
    '@site' => empty($record['site']) ? '?' : $record['site'],
    '@since' => empty($record['since']) ? '?' : $record['since'],
  ));
}

/**
 * Writes the holder's record into the lock file it holds.
 */
function _provision_expim_write_record() {
  $state = &_provision_expim_state();
  if (!$state['fp']) {
    return;
  }
  $command = drush_get_command();
  $text = 'token=' . $state['token'] . "\n"
    . 'pid=' . getmypid() . "\n"
    . 'internal=' . ($state['internal'] ? '1' : '0') . "\n"
    . 'command=' . (empty($command['command']) ? '' : $command['command']) . "\n"
    . 'site=' . str_replace("\n", ' ', (string) d()->name) . "\n"
    . 'since=' . $state['since'] . "\n";
  ftruncate($state['fp'], 0);
  rewind($state['fp']);
  fwrite($state['fp'], $text);
  fflush($state['fp']);
}

/**
 * Takes the account's store lock for $owner, or finds this process already
 * working under it.
 *
 * Another task's lock is waited for, for up to expim_lock_wait seconds
 * (3600 by default), with a line every minute naming the holder; past that
 * the task fails before it touched the store.
 *
 * @return string|bool
 *   'acquired' when this call took the lock, 'held' when this process holds
 *   it already, 'inside' when an ancestor of this process holds it, FALSE
 *   when it could not be had (the error is set).
 */
function provision_expim_lock($owner, $what = '') {
  $state = &_provision_expim_state();
  if ($state['fp']) {
    return 'held';
  }
  if ($state['inside']) {
    return 'inside';
  }
  $paths = provision_expim_paths();
  $wait = max(0, (int) drush_get_option('expim_lock_wait', 3600));
  // 'c' creates it without truncating the holder's record; 'e' keeps it
  // from the commands this process runs (PHP 7.0.16 and later, 5.6 ignores
  // it), so nothing they leave running can hold the store.
  $fp = @fopen($paths['lock'], 'ce');
  if (!$fp) {
    return drush_set_error('PROVISION_EXPIM_LOCK', dt('Could not open the lock of the shared dump store, @path.', array('@path' => $paths['lock'])));
  }
  $start = time();
  $told = 0;
  while (TRUE) {
    $wouldblock = 0;
    if (flock($fp, LOCK_EX | LOCK_NB, $wouldblock)) {
      break;
    }
    $record = _provision_expim_record($paths['lock']);
    if (!empty($record['token']) && !empty($record['pid']) && _provision_expim_is_ancestor($record['pid'])) {
      fclose($fp);
      $state['inside'] = TRUE;
      $state['token'] = $record['token'];
      $state['internal'] = !empty($record['internal']);
      drush_log(dt('The shared dump store is held for this task by process @pid, which started this one.', array('@pid' => $record['pid'])), 'info');
      return 'inside';
    }
    $elapsed = time() - $start;
    if ($elapsed >= $wait) {
      fclose($fp);
      return drush_set_error('PROVISION_EXPIM_BUSY', dt('The shared dump store of this account is still held by @holder after @secs s: one task at a time may use it. Nothing of the store was touched for @what; run it again once that task has ended.', array(
        '@holder' => _provision_expim_holder_text($record),
        '@secs' => $elapsed,
        '@what' => $what === '' ? dt('this task') : $what,
      )));
    }
    if (!$told || time() - $told >= 60) {
      drush_log(dt('Waiting for the shared dump store of this account, held by @holder: @what starts when that task has ended.', array(
        '@holder' => _provision_expim_holder_text($record),
        '@what' => $what === '' ? dt('this task') : $what,
      )), 'notice');
      $told = time();
    }
    sleep(2);
  }
  $state['fp'] = $fp;
  $state['token'] = getmypid() . '-' . str_replace('.', '', uniqid('', TRUE));
  $state['owner'] = $owner;
  $state['since'] = date('Y-m-d H:i:s T');
  $state['internal'] = FALSE;
  _provision_expim_write_record();
  if ($told) {
    drush_log(dt('The shared dump store is free again after @secs s.', array('@secs' => time() - $start)), 'notice');
  }
  return 'acquired';
}

/**
 * Releases the store lock if $owner took it.
 */
function provision_expim_unlock($owner) {
  $state = &_provision_expim_state();
  if (!$state['fp'] || $state['owner'] !== $owner) {
    return FALSE;
  }
  ftruncate($state['fp'], 0);
  fflush($state['fp']);
  flock($state['fp'], LOCK_UN);
  fclose($state['fp']);
  $state['fp'] = NULL;
  $state['token'] = '';
  $state['owner'] = '';
  $state['since'] = '';
  $state['internal'] = FALSE;
  $state['flagged'] = FALSE;
  return TRUE;
}

/**
 * The token of the flow this process works in, or '' outside one.
 */
function provision_expim_flow() {
  $state = &_provision_expim_state();
  return ($state['fp'] || $state['inside']) ? $state['token'] : '';
}

/**
 * Whether this process works inside an internal flow (a Clone, Migrate,
 * Restore or copying upgrade) that holds the store: its own, or the one of
 * the process that started it. A flag on disk alone is no longer enough:
 * with every flow under the store lock, a flag no live flow holds is a
 * leftover of one that died.
 */
function provision_internal_flow_active() {
  $state = &_provision_expim_state();
  if (!($state['fp'] || $state['inside']) || !$state['internal']) {
    return FALSE;
  }
  $paths = provision_expim_paths();
  return is_file($paths['flag']);
}

/**
 * Raises the internal flow flag for this process's flow, under the store
 * lock: a flow waits here for another flow on the account to end, when its
 * command's validate did not take the store already.
 *
 * The flow that holds the lock writes the flag anew the first time it sets
 * it. No other flow can be live then, so a flag already there is a dead
 * flow's, and the import's freshness test must count from this flow's start.
 *
 * @return bool
 *   FALSE when the store could not be had (the error is set).
 */
function provision_internal_flag_set($description) {
  $command = drush_get_command();
  $got = provision_expim_lock('flow', empty($command['command']) ? '' : dt('this @command', array('@command' => $command['command'])));
  if (!$got) {
    return FALSE;
  }
  $state = &_provision_expim_state();
  $paths = provision_expim_paths();
  $fresh = $state['fp'] && !$state['flagged'];
  $state['internal'] = TRUE;
  if ($state['fp']) {
    $state['flagged'] = TRUE;
  }
  _provision_expim_write_record();
  if ($fresh || !is_file($paths['flag'])) {
    provision_file()->file_put_contents($paths['flag'], "Internal-DB-Backup \n")
      ->succeed('Generated blank ' . $description)
      ->fail('Could not generate ' . $description);
  }
  return TRUE;
}

/**
 * Lowers the internal flow flag at the end of this process's flow, then
 * releases the store. A process that works under no flow leaves the flag
 * alone: it belongs to another task (a task that gave up waiting for the
 * store rolls back without the flag of the task it waited for).
 */
function provision_internal_flag_clear($description) {
  $state = &_provision_expim_state();
  if (!$state['fp'] && !$state['inside']) {
    return;
  }
  $paths = provision_expim_paths();
  if (is_file($paths['flag'])) {
    provision_file()->unlink($paths['flag'])
      ->succeed('Removed ' . $description)
      ->fail('Could not remove ' . $description);
  }
  provision_expim_unlock('flow');
}

/**
 * Marks the finished dump in the store as this flow's: the flow's token
 * and the checksum of the dump's metadata, the file mydumper writes last.
 */
function provision_expim_mark_store() {
  $token = provision_expim_flow();
  $paths = provision_expim_paths();
  $sum = is_file($paths['store'] . '/metadata') ? @md5_file($paths['store'] . '/metadata') : FALSE;
  if ($token === '' || !$sum) {
    return FALSE;
  }
  $tmp = $paths['mark'] . '.' . getmypid();
  if (@file_put_contents($tmp, 'token=' . $token . "\n" . 'metadata=' . $sum . "\n") === FALSE || !@rename($tmp, $paths['mark'])) {
    @unlink($tmp);
    drush_log(dt('Could not mark the dump in the shared store as this task\'s, @path: no other site\'s database can be imported from it.', array('@path' => $paths['mark'])), 'warning');
    return FALSE;
  }
  return TRUE;
}

/**
 * Whether the dump in the store is the one this process's flow marked.
 */
function provision_expim_store_is_mine() {
  $token = provision_expim_flow();
  if ($token === '') {
    return FALSE;
  }
  $paths = provision_expim_paths();
  $mark = _provision_expim_record($paths['mark']);
  if (empty($mark['token']) || empty($mark['metadata']) || $mark['token'] !== $token) {
    return FALSE;
  }
  $sum = is_file($paths['store'] . '/metadata') ? @md5_file($paths['store'] . '/metadata') : FALSE;
  return $sum !== FALSE && $sum === $mark['metadata'];
}

/**
 * Removes the store's mark once its dump has been moved aside.
 */
function provision_expim_unmark_store() {
  $paths = provision_expim_paths();
  if (is_file($paths['mark'])) {
    @unlink($paths['mark']);
  }
}

/**
 * Execute a command against a specific context object.
 *
 * @param $target
 *   the context to operate on, @ prefix is optional.
 * @param $command
 *   drush command passed to drush_invoke_process().
 * @param $arguments
 *   drush arguments passed to drush_invoke_process().
 * @param $data
 *   drush data passed to drush_invoke_process().
 * @param $mode
 *   drush IPC mode (GET/POST) passed to drush_invoke_process().
 *
 * @see drush_invoke_process()
 */
function provision_backend_invoke($target, $command, $arguments = array(), $data = array(), $mode = 'GET') {
  $context = '@' . ltrim($target, '@');
  $backend_options = array('method' => $mode, 'integrate' => TRUE, 'dispatch-using-alias' => TRUE);
  // The commands sent here exist only in the Drush running Aegir. Left to
  // pick, Drush dispatches to a target whose root has no index.php (a
  // Composer project registered at its top folder) through the project's own
  // vendor/bin/drush, a modern Drush that runs none of them and reports
  // nothing back. An alias that names its own drush-script still wins.
  $record = drush_sitealias_get_record($context);
  if (empty($record['remote-host'])) {
    $backend_options['drush-script'] = DRUSH_COMMAND;
  }
  return drush_invoke_process($context, $command, $arguments, $data, $backend_options);
}

/**
 * Validate a revert-artifact leftover directory name.
 *
 * Strict allowlist: a lowercase domain-shaped basename carrying the .restore
 * or .original revert-artifact suffix. No slashes, no dot-dot, no leading dot
 * -- the name is later joined to the platform root by the leftover commands,
 * so this is the traversal guard as much as the artifact-pattern gate. The
 * frontend mirrors this pattern when recording manageable leftovers; keep the
 * two in sync.
 *
 * @param string $name
 *   The candidate directory basename.
 *
 * @return bool
 *   TRUE when the name is a well-formed revert-artifact leftover name.
 */
function _provision_leftover_valid_name($name) {
  if (!is_string($name) || $name === '' || strlen($name) > 200) {
    return FALSE;
  }
  if (strpos($name, '..') !== FALSE) {
    return FALSE;
  }
  return (bool) preg_match('/^[a-z0-9][a-z0-9.-]*\.(restore|original)$/', $name);
}

/**
 * Parse the db credentials out of a site-dir settings.php without including it.
 *
 * Regex-parse (never include -- the file runs code) targeting the literal-creds
 * branch every provision settings template emits when BOA uncloaks credentials:
 * the D7+ $databases array and the Backdrop scalar $database array both carry
 * 'database' => "<name>" / 'host' => "<host>" lines. The cloaked $_SERVER
 * variant carries no literal name at all, and cloaking is now the default, so
 * the sibling drushrc.php -- which holds the same values as plain $options
 * literals -- is parsed as a second source whenever settings.php yields
 * nothing. Parsed the same way, never included. Both callers (the expose-time
 * record and the purge-time re-parse) go through this one function, so the
 * two-source agreement the purge gate depends on is preserved.
 *
 * @param string $dir
 *   Absolute path of the site directory holding settings.php.
 *
 * @return array
 *   array('db_name' => string, 'db_host' => string) -- empty strings when the
 *   file is missing or the pattern is not found.
 */
function _provision_leftover_parse_settings($dir) {
  $result = array('db_name' => '', 'db_host' => '');
  $settings = $dir . '/settings.php';
  if (!is_file($settings) || !is_readable($settings)) {
    return $result;
  }
  $body = file_get_contents($settings);
  if ($body === FALSE) {
    return $result;
  }
  if (preg_match('/[\'"]database[\'"]\s*=>\s*["\']([A-Za-z0-9_]+)["\']/', $body, $m)) {
    $result['db_name'] = $m[1];
  }
  if (preg_match('/[\'"]host[\'"]\s*=>\s*["\']([A-Za-z0-9._-]+)["\']/', $body, $m)) {
    $result['db_host'] = $m[1];
  }
  if ($result['db_name'] !== '') {
    return $result;
  }
  // Cloaked settings.php holds no literal credentials -- they arrive as
  // fastcgi_param -- and cloaking is the default, so without this arm the
  // orphan copy database of every leftover would be left on the server
  // forever. The sibling drushrc.php carries the same values as plain
  // $options literals (var_export'd, always single-quoted). Parsed with the
  // same charsets as above and NEVER included: it is Drush configuration and
  // must not execute here.
  return _provision_leftover_parse_drushrc($dir, $result);
}

/**
 * Parse the db name and host out of a site directory's drushrc.php.
 *
 * The values sit there as plain $options literals (var_export'd, always
 * single-quoted); parsed, never included. A db host already in $result
 * (from settings.php) is kept.
 *
 * @param string $dir
 *   Absolute path of the site directory.
 * @param array $result
 *   array('db_name' => string, 'db_host' => string) found so far.
 *
 * @return array
 *   The same shape, filled from drushrc.php where it holds the values.
 */
function _provision_leftover_parse_drushrc($dir, $result = array('db_name' => '', 'db_host' => '')) {
  $drushrc = $dir . '/drushrc.php';
  if (!is_file($drushrc) || !is_readable($drushrc)) {
    return $result;
  }
  $rc_body = file_get_contents($drushrc);
  if ($rc_body === FALSE) {
    return $result;
  }
  if (preg_match('/\$options\s*\[\s*[\'"]db_name[\'"]\s*\]\s*=\s*[\'"]([A-Za-z0-9_]+)[\'"]\s*;/', $rc_body, $m)) {
    $result['db_name'] = $m[1];
  }
  if ($result['db_host'] === ''
    && preg_match('/\$options\s*\[\s*[\'"]db_host[\'"]\s*\]\s*=\s*[\'"]([A-Za-z0-9._-]+)[\'"]\s*;/', $rc_body, $m)) {
    $result['db_host'] = $m[1];
  }
  return $result;
}

/**
 * Per-CMS leftover credential resolvers (foreign-CMS leftovers carry no
 * settings.php, so the Drupal parse yields nothing and a later purge would
 * orphan the database). Each CMS adds one arm here; keep 5.6-parse-safe.
 */
function _provision_leftover_parse_foreign_cms($dir) {
  $result = array('db_name' => '', 'db_host' => '');
  // Textpattern: sites/<name>/private/config.php ($txpcfg scalar keys).
  $txp_config = $dir . '/private/config.php';
  if (is_file($txp_config) && is_readable($txp_config)) {
    $body = file_get_contents($txp_config);
    if ($body !== FALSE) {
      if (preg_match('/\$txpcfg\s*\[\s*[\'"]db[\'"]\s*\]\s*=\s*[\'"]([A-Za-z0-9_]+)[\'"]/', $body, $m)) {
        $result['db_name'] = $m[1];
      }
      if (preg_match('/\$txpcfg\s*\[\s*[\'"]host[\'"]\s*\]\s*=\s*[\'"]([A-Za-z0-9._:-]+)[\'"]/', $body, $m)) {
        // TXP stores host:port in one key; every consumer of db_host here
        // compares against bare hostnames (localhost / 127.0.0.1 / the
        // server's remote_host), so a ':port' suffix would fail every match
        // and the purge would leave the orphan database in place -- defeating
        // the whole point of this resolver on non-3306 (ProxySQL) topologies.
        $host = $m[1];
        $colon = strrpos($host, ':');
        if ($colon !== FALSE) {
          $host = substr($host, 0, $colon);
        }
        $result['db_host'] = $host;
      }
      return $result;
    }
  }
  // Grav: a capsule (sites/<name>/system/defines.php) carries no settings
  // file; one with a database names it in its own drushrc.php, one on the
  // 'none' server names none.
  if (is_file($dir . '/system/defines.php')) {
    return _provision_leftover_parse_drushrc($dir, $result);
  }
  return $result;
}

/**
 * Check whether any OTHER site dir on the platform references a database.
 *
 * Sweeps every sites/<dir>/settings.php except the leftover being purged;
 * a match means the database is NOT an orphan (typically the crashed-mid-swap
 * shape, where the artifact and the live site dir still share credentials).
 *
 * @param string $root
 *   The platform root.
 * @param string $leftover
 *   The leftover directory name being purged (excluded from the sweep).
 * @param string $db_name
 *   The database name to look for.
 *
 * @return string
 *   The first referencing directory name, or '' when none reference it.
 */
function _provision_leftover_db_in_use($root, $leftover, $db_name) {
  $handle = opendir($root . '/sites');
  if (!$handle) {
    // Cannot prove the negative -- report "in use" so the drop is skipped.
    drush_log(dt('Cannot open @path to prove the database is orphaned.', array('@path' => $root . '/sites')), 'warning');
    return dt('(unreadable sites directory)');
  }
  $found = '';
  while (FALSE !== ($subdir = readdir($handle))) {
    if ($subdir === '.' || $subdir === '..' || $subdir === $leftover) {
      continue;
    }
    $dir = $root . '/sites/' . $subdir;
    if (!is_dir($dir) || is_link($dir)) {
      continue;
    }
    $other = _provision_leftover_parse_settings($dir);
    if ($other['db_name'] === '') {
      $other = _provision_leftover_parse_foreign_cms($dir);
    }
    if ($other['db_name'] !== '' && $other['db_name'] === $db_name) {
      $found = $subdir;
      break;
    }
  }
  closedir($handle);
  return $found;
}

/**
 * The real path of a directory, also when it is gone and its parent is not.
 */
function _provision_dir_real($dir) {
  $dir = rtrim((string) $dir, '/');
  if ($dir === '') {
    return '';
  }
  $real = realpath($dir);
  if ($real !== FALSE) {
    return $real;
  }
  $parent = realpath(dirname($dir));
  return ($parent === FALSE) ? $dir : rtrim($parent, '/') . '/' . basename($dir);
}

/**
 * Whether a site directory names a database as its own.
 *
 * Looked for by its name in the two files the backend writes there, read as
 * text and never included: an array's 'database' => '<name>' and a MySQL URL
 * in settings.php, $options['db_name'] = '<name>' in drushrc.php. Not a
 * connection to another site's database, which a migration source block
 * assigns as ['database'] = '<name>'. A name in a comment counts.
 */
function _provision_dir_names_db($dir, $db_name) {
  $name = preg_quote($db_name, '/');
  $patterns = array(
    'settings.php' => array('/[\'"]database[\'"]\s*=>\s*[\'"]' . $name . '[\'"]/', '/\bmysqli?:\/\/[^\s\'"]*\/' . $name . '(?:\?[^\s\'"]*)?[\'"]/'),
    'drushrc.php' => array('/[\'"]db_name[\'"]\s*\]\s*=\s*[\'"]' . $name . '[\'"]/'),
  );
  foreach ($patterns as $file => $list) {
    $text = is_file($dir . '/' . $file) ? @file_get_contents($dir . '/' . $file, FALSE, NULL, 0, 16777216) : FALSE;
    if (!is_string($text) || strpos($text, $db_name) === FALSE) {
      continue;
    }
    foreach ($list as $pattern) {
      if (preg_match($pattern, $text)) {
        return TRUE;
      }
    }
  }
  return FALSE;
}

/**
 * The directory of another site that names a database as its own, or ''.
 *
 * A copy whose making was cut off still names the database of the site it
 * was copied from, and the next Verify of its platform lists it as a site of
 * its own: what drops its database then drops the live site's. Asked before
 * a task drops the database of a site that exists. Read are the directories
 * every site alias of the account records, with what an interrupted task
 * left beside them (.restore, .original), and every directory beside this
 * site's; one that cannot be listed counts as holding one that names it. A
 * database of that name on another server is not told apart.
 *
 * Not another site: this one's own directory by whatever alias or path, what
 * was left beside it under its name, and the one a Migrate to another
 * database server put it in, where the name can be the same.
 *
 * @param string $db_name
 *   The database about to be dropped.
 * @param string $target
 *   The directory a Migrate to another database server put the site in, or ''.
 *
 * @return string
 *   A directory, or ''.
 */
function _provision_db_other_site($db_name, $target = '') {
  $db_name = (string) $db_name;
  if ($db_name === '' || d()->type !== 'site') {
    return '';
  }
  // This process moved and removed directories before it asks.
  clearstatcache(TRUE);
  // Also where a recorded root is the project root of a Composer codebase.
  $paths = array(d()->site_path, _provision_platform_real_docroot(d()->root) . '/sites/' . d()->uri);
  $beside = count($paths);
  if ((string) $target !== '') {
    array_push($paths, $target, _provision_platform_real_docroot(dirname(dirname($target))) . '/sites/' . basename($target));
  }
  $mine = array();
  $folders = array();
  foreach ($paths as $i => $path) {
    $real = _provision_dir_real($path);
    if ($real === '') {
      continue;
    }
    array_push($mine, $real);
    foreach (array('.restore', '.original') as $left) {
      array_push($mine, $real . $left, _provision_dir_real($path . $left));
    }
    if ($i < $beside) {
      $folders[] = dirname($real);
    }
  }

  $files = glob(drush_server_home() . '/.drush/*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    $text = @file_get_contents($file);
    if (!is_string($text) || strpos($text, "'context_type' => 'site'") === FALSE) {
      continue;
    }
    $m = array();
    $dirs = array();
    if (preg_match("/^  'site_path' => '([^'\n]+)'/m", $text, $m)) {
      $dirs[] = $m[1];
    }
    $uri = preg_match("/^  'uri' => '([^'\n]+)'/m", $text, $m) ? $m[1] : basename($file, '.alias.drushrc.php');
    if (preg_match("/^  'root' => '([^'\n]+)'/m", $text, $m)) {
      $dirs[] = rtrim($m[1], '/') . '/sites/' . $uri;
      $dirs[] = _provision_platform_real_docroot($m[1]) . '/sites/' . $uri;
    }
    foreach (array_unique($dirs) as $dir) {
      foreach (array('', '.restore', '.original') as $left) {
        $real = realpath($dir . $left);
        if ($real !== FALSE && !in_array($real, $mine, TRUE) && _provision_dir_names_db($real, $db_name)) {
          return $real;
        }
      }
    }
  }

  foreach (array_unique($folders) as $sites) {
    if (!is_dir($sites)) {
      continue;
    }
    $names = @scandir($sites);
    if (!is_array($names)) {
      drush_log(dt('Cannot open @path to see whether another site uses the database @db.', array('@path' => $sites, '@db' => $db_name)), 'warning');
      return $sites;
    }
    foreach ($names as $name) {
      $dir = $sites . '/' . $name;
      if ($name[0] === '.' || is_link($dir) || !is_dir($dir)) {
        continue;
      }
      $real = _provision_dir_real($dir);
      if (!in_array($real, $mine, TRUE) && _provision_dir_names_db($real, $db_name)) {
        return $real;
      }
    }
  }
  return '';
}

/**
 * The database credentials a site's drushrc.php records.
 *
 * Read as text and never included, the last assignment of a key taken as PHP
 * takes it. A key that is not there is not in the result.
 */
function _provision_site_recorded_creds($drushrc) {
  $creds = array();
  $text = is_file($drushrc) ? @file_get_contents($drushrc, FALSE, NULL, 0, 16777216) : FALSE;
  if (!is_string($text)) {
    return $creds;
  }
  foreach (array('db_host', 'db_port', 'db_user', 'db_passwd', 'db_name') as $key) {
    $m = array();
    if (preg_match_all('/^[ \t]*\$options\[[\'"]' . $key . '[\'"]\]\s*=\s*(?:\'((?:[^\'\\\\]|\\\\.)*)\'|"([^"\\\\$]*)"|([0-9]+))\s*;/m', $text, $m, PREG_SET_ORDER)) {
      $last = end($m);
      $creds[$key] = isset($last[3]) ? $last[3] : (isset($last[2]) ? $last[2] : str_replace(array("\\'", '\\\\'), array("'", '\\'), $last[1]));
    }
  }
  return $creds;
}

/**
 * Whether the database server refuses this site's own login to its database.
 *
 * A task drops and dumps a database with the account's login, which opens
 * every database of the server. A copy an account's move left behind can name
 * a database the move never loaded, as another site there holds it: the login
 * such a copy records is not that database's, and the server refuses it.
 *
 * Only the server's own refusal counts, 1045 and 1044, and only when every way
 * the site could log in gets it: on the host and port it records, on this
 * server by the socket and by 127.0.0.1 too, with the password as it is
 * recorded and decoded. A login locked during a load, a server that does not
 * answer, an authentication method this PHP lacks and a site that records no
 * password are no refusal, nor is a database that is gone. A copy whose login
 * does open another site's database is told apart only by the nightly's list
 * (provision_db_shared_listed()).
 *
 * Asked at a task's start, while the site's files are there. The first answer
 * is the process's: the files it was read from are gone when the task drops
 * the database, and a database that was not dumped must not be dropped. The
 * password stays in here.
 *
 * @param string $db_name
 *   The database, or '' for the one the site's drushrc.php records now.
 *
 * @return bool
 *   TRUE when the login is refused.
 */
function provision_db_login_refused($db_name = '') {
  static $answers = array();
  if (d()->type !== 'site') {
    return FALSE;
  }
  $site = (string) d()->name;
  $db_name = (string) $db_name;
  if ($db_name !== '' && isset($answers[$site][$db_name])) {
    return $answers[$site][$db_name];
  }
  $creds = _provision_site_recorded_creds(d()->site_path . '/drushrc.php');
  if (empty($creds['db_name']) || empty($creds['db_user']) || !isset($creds['db_passwd']) || $creds['db_passwd'] === '') {
    return FALSE;
  }
  if ($db_name !== '' && $creds['db_name'] !== $db_name) {
    return FALSE;
  }
  $db_name = $creds['db_name'];
  if (!isset($answers[$site][$db_name])) {
    $db = d()->service('db');
    $answers[$site][$db_name] = ($db instanceof Provision_Service_db_pdo)
      && $db->site_login_refused($creds)
      && $db->database_exists($db_name);
  }
  return $answers[$site][$db_name];
}

/**
 * Whether another account of this server names the database too.
 *
 * An account copied or moved back to a server can name the database of
 * another account there, with the original's login, which opens it for both.
 * A task reads its own account only, so a Delete or a Migrate of either site
 * dropped the other's live data. BOA's nightly finds such databases and
 * leaves each account the list of its own that another account names,
 * /data/conf/<account>_shared_dbs.txt, one name a line, root's and writable
 * by nobody else, and it names no other account. The account is the user this
 * process runs as.
 *
 * A list that is missing or cannot be read, a link or anything but a file,
 * one root does not own or one others can write names nothing: as before.
 * Read once a process.
 *
 * @param string $db_name
 *   The database, or '' for the one the site's drushrc.php records now.
 *
 * @return bool
 *   TRUE when the list names it.
 */
function provision_db_shared_listed($db_name = '') {
  static $names = NULL;
  $db_name = (string) $db_name;
  if ($db_name === '' && d()->type === 'site') {
    $creds = _provision_site_recorded_creds(d()->site_path . '/drushrc.php');
    $db_name = isset($creds['db_name']) ? (string) $creds['db_name'] : '';
  }
  if ($db_name === '') {
    return FALSE;
  }
  if ($names === NULL) {
    $names = array();
    $user = '';
    if (function_exists('posix_geteuid') && function_exists('posix_getpwuid')) {
      $pw = posix_getpwuid(posix_geteuid());
      if (is_array($pw) && isset($pw['name'])) {
        $user = (string) $pw['name'];
      }
    }
    $file = '/data/conf/' . $user . '_shared_dbs.txt';
    $st = preg_match('/^[a-z][a-z0-9_]*$/', $user) ? @lstat($file) : FALSE;
    if (is_array($st) && ($st['mode'] & 0170000) === 0100000 && $st['uid'] === 0 && ($st['mode'] & 022) === 0) {
      $text = @file_get_contents($file, FALSE, NULL, 0, 65536);
      foreach (is_string($text) ? explode("\n", $text) : array() as $line) {
        $names[trim($line)] = TRUE;
      }
    }
  }
  return isset($names[$db_name]);
}

/**
 * Stops a task that needs a dump of a database that may be another site's.
 *
 * Another account of this server names it too (provision_db_shared_listed()),
 * or this site's own login does not open it (provision_db_login_refused()).
 * Called in the task's validate phase, before anything is changed.
 *
 * @param string $task
 *   The prefix of the line in the log.
 *
 * @return bool
 *   TRUE to go on, FALSE with the error set.
 */
function provision_db_dump_allowed($task) {
  if (provision_db_shared_listed()) {
    $creds = _provision_site_recorded_creds(d()->site_path . '/drushrc.php');
    return drush_set_error('PROVISION_DB_SHARED', dt("@task/DATABASE @db is not copied: another account of this server names it too, so it may belong to another site. Nothing was changed. The server's operator is told which account that is.", array(
      '@task' => $task,
      '@db' => $creds['db_name'],
    )));
  }
  if (!provision_db_login_refused()) {
    return TRUE;
  }
  $creds = _provision_site_recorded_creds(d()->site_path . '/drushrc.php');
  return drush_set_error('PROVISION_DB_LOGIN_REFUSED', dt("@task/DATABASE @db is not copied: this site's own login does not open it, so it may belong to another site. Nothing was changed. If the database is this site's own, give its login the password this site records again on the database server, then run the task again.", array(
    '@task' => $task,
    '@db' => $creds['db_name'],
  )));
}

/**
 * Whether the database a task is about to drop stays, as another site uses it.
 *
 * Another site of this account that names it keeps it, and so do another
 * account of this server that names it (provision_db_shared_listed()) and a
 * server that refuses this site's own login to it
 * (provision_db_login_refused()).
 *
 * @param string $db_name
 *   The database.
 * @param string $task
 *   The prefix of the line in the log.
 * @param string $target
 *   The directory a Migrate to another database server put the site in, or ''.
 *
 * @return bool
 *   TRUE when it stays, with its login's grants; the line says so.
 */
function provision_db_stays($db_name, $task, $target = '') {
  $other = _provision_db_other_site($db_name, $target);
  if ($other === '') {
    if (provision_db_shared_listed($db_name)) {
      drush_log(dt("@task/DATABASE @db is kept, with its login: another account of this server names it too, so it may belong to another site.", array(
        '@task' => $task,
        '@db' => $db_name,
      )), 'warning');
      return TRUE;
    }
    if (!provision_db_login_refused($db_name)) {
      return FALSE;
    }
    drush_log(dt("@task/DATABASE @db is kept, with its login: this site's own login does not open it, so it may belong to another site.", array(
      '@task' => $task,
      '@db' => $db_name,
    )), 'warning');
    return TRUE;
  }
  drush_log(dt('@task/DATABASE @db is kept, with its login: @other names the same database.', array(
    '@task' => $task,
    '@db' => $db_name,
    '@other' => $other,
  )), 'warning');
  return TRUE;
}

/**
 * Drop the orphan copy database on the recorded db server context.
 *
 * Best-effort by design: a missing server context or an absent database logs
 * a warning and leaves the directory purge to proceed -- the drop is cleanup,
 * not the task's success criterion.
 *
 * @param string $db_name
 *   The database to drop (already through every safety gate).
 * @param string $db_host
 *   The db host the artifact's settings.php names ('' when unparsed). A
 *   non-local host must match the drop server's remote_host -- server-binding
 *   guard against dropping a same-named database on the wrong server.
 * @param string|null $server_name
 *   The db server context; NULL reads the leftover_db_server option.
 * @param string $db_user
 *   When given, the database user whose grants on the dropped database are
 *   revoked afterwards, as the deploy's own rollback does; the account goes
 *   only when nothing else is left on it (see revoke()).
 */
function _provision_leftover_drop_db($db_name, $db_host = '', $server_name = NULL, $db_user = '') {
  if (is_null($server_name)) {
    $server_name = drush_get_option('leftover_db_server', '');
  }
  if (!is_string($server_name) || $server_name === '') {
    drush_log(dt('No db server context was passed; leaving database @db in place.', array('@db' => $db_name)), 'warning');
    return;
  }
  $server = d('@' . ltrim($server_name, '@'), FALSE, FALSE);
  if (is_null($server) || !is_object($server) || $server->type !== 'server') {
    drush_log(dt('Db server context @name could not be loaded; leaving database @db in place.',
      array('@name' => $server_name, '@db' => $db_name)), 'warning');
    return;
  }
  // Server-binding guard: when the artifact names a remote db host, it must
  // be the host this server context talks to. Local spellings are trusted to
  // the frontend's server choice (single-box BOA norm).
  if (is_string($db_host) && $db_host !== ''
    && !in_array(strtolower($db_host), array('localhost', '127.0.0.1'), TRUE)) {
    $remote = isset($server->remote_host) && is_string($server->remote_host) ? $server->remote_host : '';
    if ($remote !== '' && strtolower($db_host) !== strtolower($remote)) {
      drush_log(dt('The leftover names db host @host but @name talks to @remote; leaving database @db in place.',
        array('@host' => $db_host, '@name' => $server_name, '@remote' => $remote, '@db' => $db_name)), 'warning');
      return;
    }
  }
  // service() indexes into ->services without an isset guard; probe first.
  if (!array_key_exists('db', $server->get_services())) {
    drush_log(dt('Db server context @name carries no db service; leaving database @db in place.',
      array('@name' => $server_name, '@db' => $db_name)), 'warning');
    return;
  }
  $service = $server->service('db');
  if (!$service->database_exists($db_name)) {
    drush_log(dt('Database @db does not exist on @name -- nothing to drop.',
      array('@db' => $db_name, '@name' => $server_name)), 'info');
    return;
  }
  if ($service->drop_database($db_name)) {
    drush_log(dt('Dropped the orphan copy database @db on @name.',
      array('@db' => $db_name, '@name' => $server_name)), 'ok');
    if (is_string($db_user) && $db_user !== '') {
      if ($service->revoke($db_name, $db_user)) {
        drush_log(dt('Revoked the grants of @user on @db.', array('@user' => $db_user, '@db' => $db_name)), 'ok');
      }
      else {
        drush_log(dt('Could not revoke the grants of @user on @db; revoke them manually.', array('@user' => $db_user, '@db' => $db_name)), 'warning');
      }
    }
  }
  else {
    drush_log(dt('Failed to drop database @db on @name; drop it manually if it is confirmed orphaned.',
      array('@db' => $db_name, '@name' => $server_name)), 'warning');
  }
}

/**
 * Run a command, sending output to drush logs in real time.
 *
 * The Symfony\Component\Process\Process Object is used to run this command.
 * After implementing provision_process(), you can get the Process result object
 * via drush context:
 *
 *   $process = drush_get_context('provision_process_result');
 *   print $process->getExitCode();
 *
 * @param string|array $command
 *   The command to run
 * @param null $cwd
 *   The directory to run the command in.
 * @param string $label
 *   A string to display above the command block in the front-end.
 * @param array $env
 *   A list of environment variables to set for the process.
 * @param bool $log_output
 *   Whether or not to send output to drush_log in real time.
 * @param null $error_message
 *   The error message to show after a failure. Defaults to NULL because the UI turning red and the error output is usually enough.
 * @param bool $throw_drush_error
 *   Whether or not to throw a drush error if the process fails. Defaults to TRUE.
 *
 * @return string|void
 *   The output or error output of the command.
 */
function provision_process($command, $cwd = null, $label = 'Process', $env = array(), $log_output = TRUE, $error_message = NULL, $throw_drush_error = TRUE, $log_type = 'p_info') {
  if (empty($command)) {
    return;
  }

  // Merge in env vars, inheriting the CLI's
  if (is_array($env)) {
    $env = array_merge($_SERVER, $env);
  }
  else {
    $env = $_SERVER;
  }

  // Make sure colors always come through
  $env['TERM'] = 'xterm';

  $process = new \Symfony\Component\Process\Process($command, $cwd, $env);
  $process->setTimeout(NULL);
  if ($log_output) {
    drush_log("[$label] $command", 'p_command');

    $exit_code = $process->run(function ($type, $buffer) use ($log_type) {
      drush_log($buffer, $log_type);
    });
  }
  else {
    $exit_code = $process->run();
  }

  // Save the Provision Process object to Drush Context so that implementors can access the full object.
  drush_set_context('provision_process_result', $process);
  drush_log("Provision process command exited with $exit_code", 'debug');

  // check exit code
  if ($exit_code === 0) {

    if ($log_output) {
      drush_log('', 'p_ok');
    }
    return $process->getOutput();
  }
  else {

    if ($log_output) {
      drush_log('', 'p_error');
    }

    if ($throw_drush_error) {
      drush_set_error('PROVISION_PROCESS_ERROR', !empty($error_message)? $error_message: $process->getErrorOutput());
    }
    return $process->getErrorOutput();
  }
}

/**
 * the aegir version of the backend
 *
 * @return string
 *  the aegir version as stored in the .info file, potentially
 *  including the 6.x- prefix. to get a cleaned up version, use
 *  provision_version_parts()
 *
 * @see provision_version_parts()
 */
function provision_version() {
  $ini = parse_ini_file(dirname(__FILE__) . '/provision.info');
  return $ini['version'];
}

/**
 * Aegir API implemented by this backend
 *
 * This is the major release number, the first part of the version
 * stored in the info file
 *
 * @return int
 *   a number greater than zero, 1 for 1.0 or 1.0-rc2, 2 for 2.0, etc.
 *
 * @see provision_version_parts()
 */
function provision_api_version() {
  $parts = provision_version_parts();
  return $parts[0];
}

/**
 * The different parts of the version number
 *
 * This cleans up the version number by removing the Drupal version
 * (6.x-...) and splits the remaining version on dots.
 *
 * @return array
 *   the major and minor version numbers, e.g. array(1, 0-rc3) for
 *   1.0-rc3 or array(1, 2) for 1.2
 */
function provision_version_parts() {
  $version = preg_replace('/^[^-]*-/', '', provision_version()); // remove "6.x-"
  return explode('.', $version);
}

/**
 * Normalise a context name, ensuring that it starts with one '@'.
 *
 * @param $name
 *   The context name to normalise.
 *
 * @return
 *   The normalised context name.
 */
function provision_normalise_context_name($name) {
  return '@' . ltrim($name, '@');
}

// Base class for provision exceptions.
class provisionException extends Exception {

}

/**
 * Signal for parent to continue processing.
 *
 * The primary use for this class is for the config
 * classes to be able to signal to it's caller, that
 * the configuration file was not needed, and to
 * continue on.
 */
class provisionException_continue extends provisionException {

}

/**
 * Provision class.
 *
 * This is just a container for some useful static methods.
 */
class provision {
  /**
   * The actual body of the method_invoke function.
   *
   * This is a static method so it can be re-used by some other classes
   * that aren't contexts. (notably services and configs).
   */
  static function method_invoke($object, $func, $args = array()) {
    if (method_exists($object, $func)) {
      return call_user_func_array(array($object, $func), $args);
    }
  }
}

include_once('provision.context.inc');
include_once('provision.service.inc');
include_once('provision.file.inc');

/**
 * The drushrc alias file a context's provision-save writes and --delete unlinks
 * (Provision_Config_Drushrc_Alias::filename()).
 *
 * Tested directly rather than through provision_sitealias_get_record(): that
 * wrapper caches a miss for the life of the process, and the callers below ask
 * about a name BEFORE a subprocess writes it and again after.
 */
function provision_context_alias_file($name) {
  return drush_server_home() . '/.drush/' . ltrim((string) $name, '@') . '.alias.drushrc.php';
}

/**
 * What a web server's vhost file for $uri is: 'none', 'placeholder' (the
 * parent vhost a domain that is no site gets for its subdirectory sites, told
 * apart the way Provision_Config_Nginx_Subdir::unlink_placeholder() does) or
 * 'site'. NULL when $server is no web server with a vhost directory.
 */
function _provision_vhost_kind($server, $uri) {
  $vhostd = is_object($server) ? (string) $server->http_vhostd_path : '';
  if ($vhostd === '') {
    return NULL;
  }
  // Provision_Config_Http_Site::filename().
  $file = $vhostd . '/' . $uri . (drush_get_option('provision_apache_conf_suffix', FALSE) ? '.conf' : '');
  if (!is_file($file)) {
    return 'none';
  }
  $body = @file_get_contents($file);
  if (is_string($body)
    && strpos($body, 'fastcgi_param') === FALSE
    && strpos($body, 'include  ' . $server->http_subdird_path . '/' . $uri . '/*.conf;') !== FALSE) {
    return 'placeholder';
  }
  return 'site';
}

/**
 * Refuse a Grav or Textpattern site on a subdirectory parent's name.
 *
 * A name that is only the parent of another site's subdirectory alias holds
 * a placeholder vhost serving <name>/<sub> from that site. A Grav or
 * Textpattern site carries no subdirectory sites: put on such a name, its
 * vhost replaces the placeholder and the subdirectory page stops answering
 * for as long as the site is there. Sets the error and returns FALSE when
 * $uri holds that placeholder on $server; TRUE otherwise, and when the
 * server cannot be read.
 */
function provision_refuse_cms_on_subdir_parent($server, $uri, $cms) {
  $uri = strtolower(ltrim((string) $uri, '@'));
  if (_provision_vhost_kind($server, $uri) !== 'placeholder') {
    return TRUE;
  }
  drush_set_error('PROVISION_SUBDIR_PARENT_NAME', dt('!uri is the parent of another site\'s subdirectory alias (!uri/...); a !cms site carries no subdirectory sites, so that page would stop answering there. Remove the subdirectory alias from its site first, or choose another name.', array('!uri' => $uri, '!cms' => $cms)));
  return FALSE;
}

/**
 * Record what a clone's or rename's new name had before the task writes its
 * context on $platform: in $option whether that context existed (1) or not
 * (0), in "{$option}_vhost" what its vhost file was (_provision_vhost_kind()).
 * A failure removes only what the task made
 * (provision_remove_unfinished_context()).
 */
function provision_probe_new_name($option, $new_name, $platform) {
  drush_set_option($option, is_file(provision_context_alias_file($new_name)) ? 1 : 0);
  $target = d($platform);
  $kind = is_object($target) ? _provision_vhost_kind($target->web_server, ltrim((string) $new_name, '@')) : NULL;
  if ($kind !== NULL) {
    drush_set_option($option . '_vhost', $kind);
  }
}

/**
 * Refuse a copy onto a folder left at the site directory it is to build.
 *
 * A deploy onto an existing site directory replaces it: its validate sees
 * the directory and extracts beside it, the pre hook swaps the two and the
 * post hook deletes the one that was there. That is right for a Restore
 * and for a Migrate that keeps its name on its own platform, whose folder
 * is the site's own. A Clone, a Migrate under a new name and a Migrate onto
 * another platform build a site that is not there yet, so a folder at its
 * path is something else (one no site record holds, what a failed task left)
 * and was deleted with no word but "Replacing the existing site". Called
 * from those validates, before the safety copy; the panel site's own move
 * is left out.
 *
 * @param string $task
 *   The task's name in the message: clone, migrate.
 * @param string|null $platform
 *   The target platform's context name; empty for the site's own platform.
 * @param string|null $new_name
 *   The new name (@name or name); empty for the site's own name.
 *
 * @return bool
 *   TRUE when the task may go on; FALSE with the error set.
 */
function provision_refuse_folder_at_new_name($task, $platform = NULL, $new_name = NULL) {
  if (d()->type !== 'site' || provision_is_hostmaster_site()) {
    return TRUE;
  }
  $target = empty($platform) ? d()->platform : d($platform);
  if (!is_object($target) || empty($target->root)) {
    return TRUE;
  }
  $uri = ltrim((string) $new_name, '@');
  if ($uri === '') {
    $uri = ltrim((string) d()->uri, '@');
  }
  $path = provision_auto_fix_platform_root($target->root) . '/sites/' . $uri;
  if (_provision_folder_at_new_name_state($path, d()->site_path) !== 'TAKEN') {
    return TRUE;
  }
  drush_set_error('PROVISION_FOLDER_AT_NEW_NAME', dt('@path already exists and holds no site of this task: the @task would replace it and delete what it holds. Import it as a site from its platform, or move it away, then run the task again.', array('@path' => $path, '@task' => $task)));
  return FALSE;
}

/**
 * What is at the path a copy is to build: FREE (nothing, not even a link),
 * OWN (the site's own directory, or a link to it, such as a pre-Drupal 7
 * alias link that a rename onto the alias removes itself) or TAKEN.
 */
function _provision_folder_at_new_name_state($path, $own_path) {
  clearstatcache();
  if (!file_exists($path) && !is_link($path)) {
    return 'FREE';
  }
  $real = realpath($path);
  $own = ((string) $own_path === '') ? FALSE : realpath($own_path);
  if ($real !== FALSE && $own !== FALSE && $real === $own) {
    return 'OWN';
  }
  return 'TAKEN';
}

/**
 * Refuse a copy or a rename onto a name another site still holds.
 *
 * provision-save writes whatever alias it is given. A Clone, a Migrate under
 * a new name or a Backdrop upgrade copy under a name whose alias still named
 * another site's directory wrote that alias over with the copy's platform,
 * the deploy wrote the name's vhost over, and the store check before it set
 * the holder's files store aside as an orphan: the live site then served the
 * copy. An alias whose recorded site directories are all gone (what a failed
 * task left) holds nothing and is let through, and so is one naming the
 * site's own directory. Grav and Textpattern check their new name the same
 * way in their own validates. Called before the validate changes anything.
 *
 * @param string $task
 *   The task's name in the message: clone, migrate, upgrade.
 * @param string|null $new_name
 *   The new name (@name or name); empty, or the site's own name, for none.
 *
 * @return bool
 *   TRUE when the task may go on; FALSE with the error set.
 */
function provision_refuse_live_site_at_new_name($task, $new_name = NULL) {
  if (d()->type !== 'site' || provision_is_hostmaster_site()) {
    return TRUE;
  }
  $uri = ltrim((string) $new_name, '@');
  if ($uri === '' || $uri === ltrim((string) d()->uri, '@') || $uri === ltrim((string) d()->name, '@')) {
    return TRUE;
  }
  if (!preg_match('/^[A-Za-z0-9][A-Za-z0-9._-]*$/', $uri)) {
    return TRUE;
  }
  $file = provision_context_alias_file($uri);
  clearstatcache();
  if (!is_file($file)) {
    return TRUE;
  }
  $own = ((string) d()->site_path === '') ? FALSE : realpath(d()->site_path);
  foreach (_provision_alias_file_site_dirs($file, $uri) as $dir) {
    if (!file_exists($dir) && !is_link($dir)) {
      continue;
    }
    $real = realpath($dir);
    if ($real !== FALSE && $own !== FALSE && $real === $own) {
      continue;
    }
    drush_set_error('PROVISION_NEW_NAME_HELD', dt('@uri is held by another site, whose alias names @dir: the @task would take the name over from that site. Choose another name, or delete that site first, then run the task again.', array('@uri' => $uri, '@dir' => $dir, '@task' => $task)));
    return FALSE;
  }
  return TRUE;
}

/**
 * The site directories the alias file $file records for $uri, read from the
 * file, never through d(): the process keeps every context it loads, and a
 * copy reads the new name's context again after its own provision-save.
 */
function _provision_alias_file_site_dirs($file, $uri) {
  $aliases = array();
  if ((@include $file) === FALSE || !isset($aliases[$uri]) || !is_array($aliases[$uri])) {
    return array();
  }
  $record = $aliases[$uri];
  $dirs = array();
  if (isset($record['site_path']) && is_string($record['site_path']) && $record['site_path'] !== '') {
    $dirs[] = $record['site_path'];
  }
  if (isset($record['root']) && is_string($record['root']) && $record['root'] !== '') {
    $dirs[] = rtrim($record['root'], '/') . '/sites/' . $uri;
  }
  return array_values(array_unique($dirs));
}

/**
 * Note that a Migrate's target site directory is free when its command hook
 * begins, before any verify it runs.
 *
 * A Migrate that keeps the site's name verifies the site through the front
 * end before its deploy, on the panel's record of the site. When that record
 * names the target platform (a move run by hand leaves it behind), the verify
 * builds the site directory there and fails. Noted here so that the rollback
 * can tell that directory from one that was there before the task
 * (provision_migrate_remove_verify_dir()).
 *
 * @param string|null $platform
 *   The migrate's platform argument.
 * @param string|null $new_name
 *   The migrate's new name argument.
 */
function provision_migrate_target_dir_probe($platform, $new_name = NULL) {
  $target = empty($platform) ? d()->platform : d($platform);
  if (!is_object($target) || empty($target->root)) {
    return;
  }
  $uri = ltrim((string) $new_name, '@');
  if ($uri === '') {
    $uri = ltrim((string) d()->uri, '@');
  }
  $path = provision_auto_fix_platform_root($target->root) . '/sites/' . $uri;
  if (_provision_folder_at_new_name_state($path, d()->site_path) === 'FREE') {
    drush_set_option('migrate_target_dir_free', $path);
  }
}

/**
 * Remove the site directory a failed Migrate's own verify built on its target.
 *
 * Only for a task that failed before its deploy. The verify that builds the
 * directory fails (Drush finds no settings.php for the site there), and the
 * Migrate then stops before its deploy; a deploy that did run probed the
 * directory as there before the task, and provision_remove_unfinished_target_copy()
 * keeps it. Only a directory, never a link, that was free when the command hook began
 * (provision_migrate_target_dir_probe()) and is not the site's own. The
 * verify wrote it from the site's context: its settings.php names the site's
 * own database, which stays, so the directory goes alone. The records the
 * verify wrote into the target's sites.php stay, as a removed copy's do (see
 * provision_remove_unfinished_target_copy()).
 */
function provision_migrate_remove_verify_dir() {
  $path = drush_get_option('migrate_target_dir_free', '');
  if (!is_string($path) || $path === '' || is_array(drush_get_option('migrate_target_copy', NULL))) {
    return;
  }
  if (_provision_folder_at_new_name_state($path, d()->site_path) !== 'TAKEN' || is_link($path) || !is_dir($path)) {
    return;
  }
  _provision_recursive_delete($path);
  clearstatcache();
  if (is_dir($path)) {
    drush_log(dt('Could not remove @path, which the verify of this task built on the target platform.', array('@path' => $path)), 'warning');
    return;
  }
  drush_log(dt('Removed @path, which the verify of this task built on the target platform.', array('@path' => $path)), 'notice');
}

/**
 * The platform the control panel's record of a site names, or '' when the
 * panel holds no record of it (or only a deleted one) or it cannot be read.
 *
 * Read on the panel's tables, never through node_load(), so no cache stands
 * between this and the record. A read that fails never fails the task: the
 * caller goes on as it did before.
 *
 * @param string $site
 *   The site's context name, with or without its leading @.
 *
 * @return string
 *   The platform's context name without its @, or ''.
 */
function provision_panel_site_platform($site) {
  $site = ltrim((string) $site, '@');
  if (!preg_match('/^[a-z0-9][a-z0-9.-]*$/i', $site)) {
    return '';
  }
  $php = 'return (string) db_query("SELECT hcp.name FROM {hosting_context} hcs'
    . ' INNER JOIN {hosting_site} s ON s.nid = hcs.nid'
    . ' INNER JOIN {node} n ON n.nid = s.nid AND n.vid = s.vid'
    . ' INNER JOIN {hosting_context} hcp ON hcp.nid = s.platform'
    . ' WHERE hcs.name = :name AND n.type = :type AND s.status <> -2",'
    . ' array(":name" => ' . var_export($site, TRUE) . ', ":type" => "site"))->fetchField()';
  // No error, log or output of the read's child may reach this task (Drush
  // still logs the command line, as for every backend call). A backend
  // 'integrate' key, even FALSE, still has Drush raise a child that exits
  // 255 here, and a reply with no backend packet is raised unless it is read
  // as plain output; in a task an error raised here also goes up to the panel
  // at once. So the child's errors, log and output are kept out by '#'
  // options, which Drush turns into backend options and keeps off the
  // child's command line.
  $options = array('#integrate' => FALSE, '#log' => FALSE, '#output' => FALSE);
  $backend = array('dispatch-using-alias' => TRUE, 'convert-stdout-to-backend' => TRUE);
  $record = drush_sitealias_get_record('@hostmaster');
  if (empty($record['remote-host'])) {
    $backend['drush-script'] = DRUSH_COMMAND;
  }
  $result = drush_invoke_process('@hostmaster', 'php-eval', array($php), $options, $backend);
  if (!is_array($result) || !empty($result['error_status'])
    || !isset($result['object']) || !is_string($result['object'])) {
    return '';
  }
  return ltrim($result['object'], '@');
}

/**
 * Refuse a task whose verify through the panel would put the site's context
 * on a platform the site is not on.
 *
 * A Migrate that keeps the site's name, a Clone and the copy upgrades verify
 * the site through the front end (hosting-task @site verify: the Migrate's is
 * the canary before its deploy, a copy's runs around its deploy). That verify
 * saves the site's context from the panel's record and verifies it there.
 * Neither a Migrate nor a Clone saves the context from the record when it is
 * queued, so a move made outside the panel, which leaves the record on the
 * platform the site left, reaches that verify with the record and the
 * site's alias on two platforms. On a test server one such verify passed on
 * a platform whose default site boots a database: it gave the site's
 * database user a new password its own drushrc.php no longer held, and left
 * nginx serving that platform until a reload. Refused in the task's
 * validate, before its pre hooks touch the site.
 *
 * Left alone: the panel's own site, FastTrack (no such verify), a record
 * that names the alias's platform or cannot be read, and an alias whose
 * platform does not hold the site's directory: then the record is the true
 * one, and the verify puts the alias right. When both platforms hold the
 * site's directory, as a move that stopped midway leaves them, the task is
 * refused too, with no import advised (PROVISION_PANEL_RECORD_SPLIT).
 *
 * @param string $task
 *   The task's name in the message: migrate, clone, upgrade.
 *
 * @return bool
 *   TRUE when the task may go on; FALSE with the error set.
 */
function provision_refuse_stale_panel_record($task) {
  if (d()->type !== 'site' || provision_is_hostmaster_site()) {
    return TRUE;
  }
  if (is_file(d('@server_master')->aegir_root . '/static/control/FastTrack.info')) {
    return TRUE;
  }
  if (!is_object(d()->platform) || empty(d()->platform->name)) {
    return TRUE;
  }
  clearstatcache();
  $site_path = (string) d()->site_path;
  if ($site_path === '' || !is_dir($site_path)) {
    return TRUE;
  }
  $site = ltrim((string) d()->name, '@');
  $alias = ltrim((string) d()->platform->name, '@');
  $panel = provision_panel_site_platform($site);
  if ($panel === '') {
    drush_log(dt('PANEL/RECORD no record of @site could be read in the panel; the @task goes on.', array('@site' => $site, '@task' => $task)), 'info');
    return TRUE;
  }
  if ($panel === $alias) {
    drush_log(dt('PANEL/RECORD the panel and the alias of @site both name @platform.', array('@site' => $site, '@platform' => $panel)), 'info');
    return TRUE;
  }
  // A site directory on the record's platform as well is what a move that
  // stopped midway leaves: its alias already names the target and the
  // platform it left still holds the site. The record may be the true one
  // then, and an import would record the copy the alias names.
  $panel_root = '';
  $panel_context = d('@' . $panel);
  if (is_object($panel_context) && !empty($panel_context->root)) {
    $panel_root = provision_auto_fix_platform_root($panel_context->root);
  }
  $uri = ltrim((string) d()->uri, '@');
  if ($panel_root !== '' && $uri !== '' && is_dir($panel_root . '/sites/' . $uri)) {
    drush_set_error('PROVISION_PANEL_RECORD_SPLIT', dt('The panel\'s record of @site names platform @panel and the site\'s alias names @alias, and both platforms hold a directory for the site, as a move that stopped midway leaves them. Nothing was changed. Do not import the site to bring the record in line: that would record the copy the alias names, which may be the unfinished one. Ask support.', array(
      '@site' => $site,
      '@panel' => $panel,
      '@alias' => $alias,
    )));
    return FALSE;
  }
  drush_set_error('PROVISION_PANEL_RECORD_STALE', dt('The panel\'s record of @site names platform @panel, but the site\'s alias and its directory are on @alias: a move or change made outside the panel left the record behind, and the verify this @task runs through the panel would work on @panel. Nothing was changed. Bring the record up to date with "@command", then run the @task again.', array(
    '@site' => $site,
    '@panel' => $panel,
    '@alias' => $alias,
    '@task' => $task,
    '@command' => 'drush @hostmaster hosting-import @' . $site,
  )));
  return FALSE;
}

/**
 * Remove the context a failed clone or rename-migrate left behind.
 *
 * Both write the new site's context (provision-save) before they invoke the
 * deploy on it. A deploy that fails normally drops its half-built site
 * directory and database in its own rollback (one that dies on a PHP fatal
 * runs none: provision_remove_unfinished_target_copy() removes that copy),
 * but the context stayed behind either way, so a site that never came to be
 * kept an alias in ~/.drush, the vhost its deploy wrote and, once the deploy
 * had run site:alias-convert, a yml alias in ~/.drush/sites, until something
 * else removed them. Called from the command rollbacks, which Drush runs on
 * ANY error raised after the command hook completed; so this removes nothing
 * unless the caller recorded, in the option named by $preexisted_option
 * (provision_probe_new_name(), which also records the name's vhost), that
 * it probed the name (0: free, 1: a context of that name existed before the
 * task, which is not ours to remove -- the front end never lets a clone or
 * rename target an existing site, a command-line run might), and nothing when
 * the caller recorded in $deployed_option that its deploy came through (a later
 * step failed; the site exists and keeps its context). Never the source site's
 * own context, never one of the source's own alias names (their pointer files
 * are the source's).
 *
 * The yml alias is the converted copy of the drushrc alias. The converter
 * writes two files for it: a placeholder named after the drushrc alias, and
 * the alias itself in the file named after all labels but the last, under
 * the last label (see _provision_drush10_alias_twin_remove()). BOA's
 * limited-shell worker rebuilds the whole store once the drushrc aliases
 * differ from its last finished rebuild, which the removed context makes
 * them; both are removed here with their checksums so the store is right at
 * once, and when the alias file cannot go (it holds another alias too, or was
 * edited) it stays, with its placeholder, for that rebuild.
 */
function provision_remove_unfinished_context($new_name, $preexisted_option, $deployed_option = '') {
  $new_uri = ltrim((string) $new_name, '@');
  // A context name is a hostname-like token; anything else never reaches the
  // filesystem from here.
  if ($new_uri === '' || !preg_match('/^[A-Za-z0-9][A-Za-z0-9._-]*$/', $new_uri)) {
    return;
  }
  if ($new_uri === d()->uri || '@' . $new_uri === d()->name) {
    return;
  }
  // Unwritten: the task aborted before it probed the name and before its own
  // provision-save, so whatever exists under that name is not its leftover.
  $preexisted = drush_get_option($preexisted_option, NULL);
  if ($preexisted === NULL) {
    return;
  }
  if ($preexisted) {
    drush_log(dt('The context @name existed before this task and is left in place.', array('@name' => '@' . $new_uri)), 'notice');
    return;
  }
  if ($deployed_option !== '' && drush_get_option($deployed_option, FALSE)) {
    drush_log(dt('The deploy of @name completed; its context is kept although a later step failed.', array('@name' => '@' . $new_uri)), 'notice');
    return;
  }
  if (isset(d()->drush_aliases)) {
    $own = d()->drush_aliases;
    if (!is_array($own)) {
      $own = preg_split('/[\s,]+/', (string) $own, -1, PREG_SPLIT_NO_EMPTY);
    }
    if (in_array($new_uri, $own, TRUE)) {
      return;
    }
  }
  $new_name = '@' . $new_uri;
  if (is_file(provision_context_alias_file($new_name))) {
    // The deploy's http post hook wrote the new name's vhost before a later
    // step failed, and its own rollback writes it again: it goes with the
    // context, the way a Delete removes it. Only a site vhost this task made:
    // none before (or a subdirectory parent's placeholder, which the Delete
    // path writes back while subdirectory sites remain under the name) and a
    // site vhost now. Otherwise the deploy never reached its http hook, and a
    // reload would drop the source vhost a rename's pre hook removed before
    // that rename's own rollback writes it back; or the vhost is someone
    // else's. The subdirectory configs take their site from d(), which is the
    // source here, so the unfinished context is d()'s root while its configs
    // go. Cleanup, never the rollback's verdict: the task's error state is
    // kept as it was around it.
    $pre_error = drush_get_context('DRUSH_ERROR_CODE', DRUSH_SUCCESS);
    $unfinished = d($new_name);
    $before = drush_get_option($preexisted_option . '_vhost', NULL);
    if (is_object($unfinished) && $unfinished->type === 'site'
      && ($before === 'none' || $before === 'placeholder')
      && is_object($unfinished->platform)
      && _provision_vhost_kind($unfinished->platform->web_server, $new_uri) === 'site') {
      $root = d()->name;
      d($new_name, TRUE);
      d()->service('http')->delete_config('site');
      d()->service('http')->parse_configs();
      d($root, TRUE);
    }
    drush_set_context('DRUSH_ERROR_CODE', $pre_error);
    drush_invoke_process('@none', 'provision-save', array($new_name), array('delete' => TRUE));
    drush_log(dt('Removed the context @name of the site this task left unfinished.', array('@name' => $new_name)), 'ok');
  }
  // The same home the deploy's alias conversion writes into (site:alias-convert
  // over $aegir_root/.drush/sites).
  $sites = d('@server_master')->aegir_root . '/.drush/sites';
  if (!_provision_drush10_alias_twin_remove($sites, $new_uri)) {
    drush_log(dt('The yml alias of @name shares its file or was edited; its placeholder stays for the next alias store rebuild.', array('@name' => $new_name)), 'notice');
    return;
  }
  foreach (array($sites . '/' . $new_uri . '.site.yml', $sites . '/.checksums/' . $new_uri . '.site.md5') as $path) {
    if (is_file($path)) {
      provision_file()->unlink($path)
        ->succeed('Removed @path of the unfinished site')
        ->fail('Could not remove @path of the unfinished site');
    }
  }
}

/**
 * What a failed Migrate does with the copy its deploy built.
 *
 * Once a post hook has begun to retire the source (its database dropped, its
 * directory about to go) after a deploy that came through, the copy is the
 * site: the migrate is finished forward and the record stays on the target
 * ('roll_forward'). Before that, a same-name copy has nothing pointing at it
 * and goes ('remove_copy'), as does a rename's copy whose deploy did not
 * complete; a rename whose deploy completed keeps its new context and copy
 * ('keep_new_context'). A source being retired without a confirmed deploy
 * keeps its copy untouched ('keep_copy'), which a post phase that only runs
 * after a successful deploy never reaches.
 *
 * @param bool $same_name
 *   The migrate keeps the site's name.
 * @param bool $retiring
 *   A post hook set migrate_source_retiring.
 * @param bool $deployed
 *   The deploy reported success (migrate_target_deployed).
 *
 * @return string
 *   'roll_forward', 'remove_copy', 'keep_new_context' or 'keep_copy'.
 */
function provision_migrate_failure_outcome($same_name, $retiring, $deployed) {
  if ($retiring) {
    return $deployed ? 'roll_forward' : 'keep_copy';
  }
  if ($same_name || !$deployed) {
    return 'remove_copy';
  }
  return 'keep_new_context';
}

/**
 * Whether this Migrate is a strict move.
 *
 * The command option upgrade_strict makes a Migrate that keeps the site's
 * name fail closed: on database updates that did not run to completion
 * (drush_provision_drupal_post_provision_deploy(), the Drupal 10+ update
 * window) and on a home or login page that no longer answers as it did
 * before the move (provision_upgrade_page_check()). Both are raised before
 * the post phase, so the migrate's rollback removes the copy and the site
 * stays on its old platform (provision_migrate_failure_outcome()). A rename
 * ignores the option, and so does a move that stays on the site's own
 * platform: there the deploy replaces the site in place and lets the
 * original go before it returns, so a check that failed afterwards could
 * put nothing back. The option is read from the command line alone: never a
 * context property, never set in the site scope, so no alias and no
 * drushrc.php carries it.
 *
 * @param string|null $platform
 *   The migrate's platform argument.
 * @param string|null $new_name
 *   The migrate's new name argument.
 *
 * @return bool
 *   TRUE when the option is set and the move keeps the site's name and
 *   takes it onto another platform.
 */
function provision_upgrade_strict($platform = NULL, $new_name = NULL) {
  if (!drush_get_option('upgrade_strict', FALSE)) {
    return FALSE;
  }
  if (!is_null($new_name) && ($new_name != d()->name)) {
    return FALSE;
  }
  if (is_null($platform) || ltrim((string) $platform, '@') === ltrim((string) d()->platform->name, '@')) {
    return FALSE;
  }
  return TRUE;
}

/**
 * Where the page check asks for the current site's pages.
 *
 * Always this server's loopback address, on the web server's own two ports,
 * over SSL when the site has it on. 'hosts' are the names a redirect may be
 * followed to: the site's name, its aliases and its redirection target.
 *
 * @return array
 *   'name', 'address', 'http_port', 'ssl_port', 'ssl', 'hosts'.
 */
function provision_upgrade_page_target() {
  $name = strtolower(ltrim((string) d()->uri, '@'));
  $hosts = array($name);
  $aliases = d()->aliases;
  if (is_array($aliases)) {
    foreach ($aliases as $alias) {
      if (is_string($alias) && trim($alias) !== '') {
        $hosts[] = strtolower(trim($alias));
      }
    }
  }
  $redirection = d()->redirection;
  if (is_string($redirection) && trim($redirection) !== '') {
    $hosts[] = strtolower(trim($redirection));
  }
  return array(
    'name' => $name,
    'address' => '127.0.0.1',
    'http_port' => (int) d()->server->http_port,
    'ssl_port' => (int) d()->server->http_ssl_port,
    'ssl' => (bool) d()->ssl_enabled,
    'hosts' => array_values(array_unique($hosts)),
  );
}

/**
 * One request of the page check: a raw HTTP/1.0 GET over a socket.
 *
 * HTTP/1.0 with "Connection: close": the reply is never chunked and ends
 * when the server closes. Over SSL the requested name is sent as SNI and
 * the peer is not verified, the answer comes from the address given. The
 * User-Agent is the one BOA's own requests send, which no bot or load rule
 * matches; the cookie keeps the page caches out.
 *
 * @param string $address
 *   The address to connect to.
 * @param int $port
 *   The port to connect to.
 * @param bool $ssl
 *   Whether to speak SSL on it.
 * @param string $host
 *   The name to ask for (Host header and SNI).
 * @param string $path
 *   The path, with its query.
 * @param int $timeout
 *   Seconds for the whole request, the connect included.
 *
 * @return array
 *   'ended' is 'answered', or how the request did not answer: 'connect' (no
 *   connection, refused or no handshake), 'timeout', 'empty' (closed with no
 *   reply, as the web server does for a request it drops). When answered:
 *   'status', 'location' (the first Location header), 'server_names' (every
 *   X-Server-Name value, lower case) and 'error_text' (the body is Drupal's
 *   error page).
 */
function _provision_upgrade_page_request($address, $port, $ssl, $host, $path, $timeout) {
  $reply = array(
    'ended' => 'connect',
    'status' => 0,
    'location' => '',
    'server_names' => array(),
    'error_text' => FALSE,
  );
  $port = (int) $port;
  $timeout = max(1, (int) $timeout);
  if ($port < 1 || $port > 65535) {
    return $reply;
  }
  $context = stream_context_create(array('ssl' => array(
    'peer_name' => $host,
    'SNI_enabled' => TRUE,
    'SNI_server_name' => $host,
    'verify_peer' => FALSE,
    'verify_peer_name' => FALSE,
    'allow_self_signed' => TRUE,
  )));
  $started = microtime(TRUE);
  $errno = 0;
  $errstr = '';
  // Silenced: a refused connection is an answer here, not a PHP warning in
  // the task log (and SNI_server_name, which PHP 5.6 still reads, is noted
  // as deprecated on every connect).
  $socket = @stream_socket_client(($ssl ? 'ssl' : 'tcp') . '://' . $address . ':' . $port, $errno, $errstr, $timeout, STREAM_CLIENT_CONNECT, $context);
  if (!$socket) {
    if ((microtime(TRUE) - $started) >= $timeout) {
      $reply['ended'] = 'timeout';
    }
    return $reply;
  }
  stream_set_timeout($socket, $timeout);
  $request = 'GET ' . $path . " HTTP/1.0\r\n"
    . 'Host: ' . $host . "\r\n"
    . "User-Agent: iCabProXy\r\n"
    . "Cookie: NoCacheID=1\r\n"
    . "Accept: text/html\r\n"
    . "Connection: close\r\n\r\n";
  $raw = '';
  if (@fwrite($socket, $request) !== FALSE) {
    // A megabyte is far more than the head and the error page's text need.
    while (!feof($socket) && strlen($raw) < 1048576) {
      // The limit is for the whole reply: each read gets what is left of it.
      $left = $timeout - (microtime(TRUE) - $started);
      if ($left > 0) {
        stream_set_timeout($socket, (int) ceil($left));
        $chunk = @fread($socket, 8192);
        $meta = stream_get_meta_data($socket);
      }
      if ($left <= 0 || !empty($meta['timed_out'])) {
        fclose($socket);
        $reply['ended'] = 'timeout';
        return $reply;
      }
      if ($chunk === FALSE) {
        break;
      }
      $raw .= $chunk;
    }
  }
  fclose($socket);
  $cut = strpos($raw, "\r\n\r\n");
  $head = ($cut === FALSE) ? $raw : (string) substr($raw, 0, $cut);
  $body = ($cut === FALSE) ? '' : (string) substr($raw, $cut + 4);
  $lines = explode("\r\n", $head);
  $match = array();
  if (!preg_match('`^HTTP/\d\.\d (\d{3})(?:\s|$)`', $lines[0], $match) || (int) $match[1] < 200) {
    $reply['ended'] = 'empty';
    return $reply;
  }
  $reply['ended'] = 'answered';
  $reply['status'] = (int) $match[1];
  foreach (array_slice($lines, 1) as $line) {
    $colon = strpos($line, ':');
    if ($colon === FALSE) {
      continue;
    }
    $header = strtolower(trim((string) substr($line, 0, $colon)));
    $value = trim((string) substr($line, $colon + 1));
    if ($header === 'location' && $reply['location'] === '') {
      $reply['location'] = $value;
    }
    elseif ($header === 'x-server-name') {
      $reply['server_names'][] = strtolower($value);
    }
  }
  $reply['error_text'] = (strpos($body, 'The website encountered an unexpected error') !== FALSE);
  return $reply;
}

/**
 * Where a redirect of the page check leads.
 *
 * Read by hand: parse_url() answers differently across PHP versions. An
 * absolute Location gives its scheme (http or https only) and its whole
 * authority as the host, so one that names a port or userinfo matches none
 * of the site's names and is not followed; that test is the caller's. A
 * relative Location is resolved against the request's own scheme, name and
 * path.
 *
 * @param string $location
 *   The Location header.
 * @param string $scheme
 *   The scheme of the request that got it, 'http' or 'https'.
 * @param string $host
 *   The name that request asked for.
 * @param string $path
 *   The path that request asked for, with its query.
 *
 * @return array|false
 *   'scheme', 'host' (lower case) and 'path' (with its query), or FALSE
 *   for a Location that cannot be followed.
 */
function _provision_upgrade_page_location($location, $scheme, $host, $path) {
  $location = trim((string) $location);
  $hash = strpos($location, '#');
  if ($hash !== FALSE) {
    $location = (string) substr($location, 0, $hash);
  }
  if ($location === '' || preg_match('`[\x00-\x20\x7f]`', $location)) {
    return FALSE;
  }
  $match = array();
  if (preg_match('`^([A-Za-z][A-Za-z0-9+.\-]*)://([^/?]*)(.*)$`', $location, $match)) {
    $scheme = strtolower($match[1]);
    $host = strtolower($match[2]);
    $rest = $match[3];
  }
  elseif (preg_match('`^//([^/?]*)(.*)$`', $location, $match)) {
    $host = strtolower($match[1]);
    $rest = $match[2];
  }
  elseif (preg_match('`^[A-Za-z][A-Za-z0-9+.\-]*:`', $location)) {
    return FALSE;
  }
  else {
    $query = strpos($path, '?');
    $bare = ($query === FALSE) ? $path : (string) substr($path, 0, $query);
    if ($location[0] === '/') {
      $rest = $location;
    }
    elseif ($location[0] === '?') {
      $rest = $bare . $location;
    }
    else {
      $slash = strrpos($bare, '/');
      $rest = (($slash === FALSE) ? '/' : (string) substr($bare, 0, $slash + 1)) . $location;
    }
  }
  if (($scheme !== 'http' && $scheme !== 'https') || $host === '') {
    return FALSE;
  }
  if ($rest === '' || $rest[0] === '?') {
    $rest = '/' . $rest;
  }
  return array('scheme' => $scheme, 'host' => $host, 'path' => $rest);
}

/**
 * Take the page check's own query parameter out of a path it follows.
 *
 * Each chain of requests carries a random parameter, added to every request:
 * a redirect that hands the query on would otherwise carry it twice.
 */
function _provision_upgrade_page_untoken($url, $token) {
  $url = str_replace('?' . $token . '&', '?', (string) $url);
  $url = str_replace('&' . $token, '', $url);
  return str_replace('?' . $token, '', $url);
}

/**
 * The place a Location names: the address without its query and fragment.
 *
 * What a chain that ended on a redirect is recorded and compared by. The
 * query is left out on purpose: a sign-on redirect carries a new state value
 * on every request, and the probe's own random parameter comes back inside a
 * return address, encoded. Printable and bounded: the site's code wrote it,
 * and it goes into the log.
 */
function _provision_upgrade_page_place($location) {
  $location = (string) preg_replace('`[^\x21-\x7e]`', '', (string) $location);
  $cut = strcspn($location, '?#');
  return (string) substr($location, 0, min($cut, 255));
}

/**
 * One page of the page check: the request, its redirects and one retry.
 *
 * A redirect is followed at most three times, always to the address given
 * and on the port its scheme selects, never through DNS, and only to one of
 * the names in $hosts (the site's own name, its aliases, its redirection
 * target): the site's code sets the Location and this runs in the backend.
 * Any other Location ends the chain on that redirect. The whole chain is
 * tried once more after $retry_wait seconds when it ended without an
 * answer or on 502 or 504.
 *
 * A status alone cannot tell a site from no site: a name with no vhost and
 * a disabled site answer 200 with the server's default page. The site's own
 * vhost adds X-Server-Name with the site's name to what PHP answers, which
 * the web server sends on 2xx and 3xx answers only. So a final 2xx is the
 * site's own ('own') only when it carries that header with the site's name.
 *
 * @param string $name
 *   The site's name.
 * @param string $path
 *   The page: '/' or '/user/login'.
 * @param string $address
 *   The address every request connects to.
 * @param int $http_port
 *   The web server's plain port there.
 * @param int $ssl_port
 *   Its SSL port there.
 * @param bool $ssl
 *   Whether the first request goes over SSL.
 * @param array $hosts
 *   The names a redirect may be followed to.
 * @param int $timeout
 *   Seconds per request.
 * @param int $retry_wait
 *   Seconds before the one retry.
 *
 * @return array
 *   'ended' ('answered', 'connect', 'timeout' or 'empty'), 'status' (the
 *   final one), 'location' (when the chain ended on a redirect: the place
 *   it names, see _provision_upgrade_page_place()), 'own', 'error_text',
 *   'hops' (redirects followed).
 */
function provision_upgrade_page_probe($name, $path, $address, $http_port, $ssl_port, $ssl, $hosts = array(), $timeout = 30, $retry_wait = 10) {
  $name = strtolower((string) $name);
  $allowed = array($name => TRUE);
  if (is_array($hosts)) {
    foreach ($hosts as $allowed_host) {
      $allowed[strtolower((string) $allowed_host)] = TRUE;
    }
  }
  $record = array();
  for ($attempt = 0; $attempt < 2; $attempt++) {
    if ($attempt && $retry_wait > 0) {
      sleep((int) $retry_wait);
    }
    $record = _provision_upgrade_page_chain($name, $path, $address, $http_port, $ssl_port, $ssl, $allowed, $timeout);
    if ($record['ended'] === 'answered' && $record['status'] != 502 && $record['status'] != 504) {
      break;
    }
  }
  return $record;
}

/**
 * One chain of requests for provision_upgrade_page_probe().
 */
function _provision_upgrade_page_chain($name, $path, $address, $http_port, $ssl_port, $ssl, $allowed, $timeout) {
  $token = 'boa_probe=' . mt_rand(100000, 999999);
  $scheme = $ssl ? 'https' : 'http';
  $host = $name;
  $record = array();
  for ($hop = 0; $hop <= 3; $hop++) {
    $asked = $path . ((strpos($path, '?') === FALSE) ? '?' : '&') . $token;
    $reply = _provision_upgrade_page_request($address, ($scheme === 'https') ? $ssl_port : $http_port, $scheme === 'https', $host, $asked, $timeout);
    $record = array(
      'ended' => $reply['ended'],
      'status' => $reply['status'],
      'location' => '',
      'own' => FALSE,
      'error_text' => $reply['error_text'],
      'hops' => $hop,
    );
    if ($reply['ended'] !== 'answered') {
      return $record;
    }
    if ($reply['status'] < 300) {
      $record['own'] = (count($reply['server_names']) > 0 && array_unique($reply['server_names']) === array($name));
      return $record;
    }
    if ($reply['status'] >= 400) {
      return $record;
    }
    $record['location'] = _provision_upgrade_page_place($reply['location']);
    $next = _provision_upgrade_page_location($reply['location'], $scheme, $host, $path);
    if ($hop == 3 || $next === FALSE || !isset($allowed[$next['host']])) {
      return $record;
    }
    if ((int) (($next['scheme'] === 'https') ? $ssl_port : $http_port) < 1) {
      return $record;
    }
    $scheme = $next['scheme'];
    $host = $next['host'];
    $path = _provision_upgrade_page_untoken($next['path'], $token);
  }
  return $record;
}

/**
 * The site's home and login pages, as the page check reads them.
 *
 * @param array $target
 *   See provision_upgrade_page_target().
 *
 * @return array
 *   'home' and 'login', each a provision_upgrade_page_probe() record.
 */
function provision_upgrade_pages($target, $timeout = 30, $retry_wait = 10) {
  $pages = array();
  foreach (array('home' => '/', 'login' => '/user/login') as $page => $path) {
    $pages[$page] = provision_upgrade_page_probe($target['name'], $path, $target['address'], $target['http_port'], $target['ssl_port'], $target['ssl'], $target['hosts'], $timeout, $retry_wait);
  }
  return $pages;
}

/**
 * What kind of answer a page record is.
 *
 * @return string
 *   'none' (no answer, or no record), 'own' (the site's own 2xx), 'foreign'
 *   (a 2xx that is not the site's own: the server's default page),
 *   'redirect' (the chain ended on a 3xx) or 'error' (4xx or 5xx).
 */
function _provision_upgrade_page_kind($record) {
  if (!is_array($record) || !isset($record['ended']) || $record['ended'] !== 'answered') {
    return 'none';
  }
  if ($record['status'] < 300) {
    return empty($record['own']) ? 'foreign' : 'own';
  }
  return ($record['status'] < 400) ? 'redirect' : 'error';
}

/**
 * A page record in a few words, for the log.
 */
function _provision_upgrade_page_says($record) {
  if (!is_array($record) || !isset($record['ended'])) {
    return dt('not read');
  }
  switch ($record['ended']) {
    case 'connect':
      return dt('no connection');

    case 'timeout':
      return dt('no answer in time');

    case 'empty':
      return dt('closed with no reply');
  }
  $kind = _provision_upgrade_page_kind($record);
  if ($kind === 'foreign') {
    return dt('@status not from this site', array('@status' => $record['status']));
  }
  if ($kind === 'redirect') {
    return dt('@status to !location', array('@status' => $record['status'], '!location' => ($record['location'] === '') ? dt('nowhere') : $record['location']));
  }
  if (!empty($record['error_text'])) {
    return dt("@status with Drupal's error page", array('@status' => $record['status']));
  }
  return (string) $record['status'];
}

/**
 * Compare one page with its baseline.
 *
 * @return array
 *   The verdict and, for a failure, what the page did, as the rest of the
 *   sentence "the home page ...". Verdicts: 'skip' (the baseline cannot be
 *   compared with: it did not answer, or was a 2xx that is not the site's
 *   own), 'inconclusive' (closed with no reply after the retry, which is
 *   what the web server's flood limit does), 'pass', 'fail'.
 */
function _provision_upgrade_page_verdict($was, $now) {
  $was_kind = _provision_upgrade_page_kind($was);
  if ($was_kind === 'none' || $was_kind === 'foreign') {
    return array('skip', '');
  }
  $now_kind = _provision_upgrade_page_kind($now);
  $ended = (is_array($now) && isset($now['ended'])) ? $now['ended'] : 'empty';
  if ($ended === 'empty') {
    return array('inconclusive', '');
  }
  if ($ended === 'connect') {
    return array('fail', dt('could not be reached'));
  }
  if ($ended === 'timeout') {
    return array('fail', dt('did not answer in time'));
  }
  if ($now_kind === 'foreign') {
    return array('fail', dt('was not served by this site'));
  }
  // A status that is an error says it by its number; Drupal's error page
  // under a status that is none needs the words.
  $answered = (!empty($now['error_text']) && $now['status'] < 400) ? dt('showed an error') : dt('answered @status', array('@status' => $now['status']));
  if ($was_kind === 'own') {
    // The site's own page must still be the site's own page.
    return ($now_kind === 'own' && empty($now['error_text'])) ? array('pass', '') : array('fail', $answered);
  }
  if ($was_kind === 'redirect') {
    // Like for like: the same redirect to the same place (recorded without
    // its query, see _provision_upgrade_page_place()).
    if ($now_kind === 'redirect' && $now['status'] == $was['status'] && $now['location'] === $was['location']) {
      return array('pass', '');
    }
    if ($now_kind === 'redirect') {
      return array('fail', dt('answered @status to !location', array('@status' => $now['status'], '!location' => ($now['location'] === '') ? dt('nowhere') : $now['location'])));
    }
    return array('fail', $answered);
  }
  // A page that answered 4xx or 5xx before (basic auth, maintenance): only
  // a worse class fails it.
  if ($was['status'] < 500 && $now['status'] >= 500) {
    return array('fail', $answered);
  }
  return array('pass', '');
}

/**
 * Compare the two pages after a move with their baseline.
 *
 * @param array|null $baseline
 *   provision_upgrade_pages() before the move.
 * @param array $now
 *   The same after it.
 *
 * @return array
 *   'outcome': 'pass'; 'fail' (a page no longer answers as it did; 'failed'
 *   holds the sentences); 'inconclusive' (a page was closed with no reply
 *   after the retry; 'unclear' names the pages); 'not_checked' (the home
 *   page's baseline cannot be compared with). 'left_out' names a login page
 *   whose own baseline cannot be compared with beside a home page that was
 *   checked. 'summary' is the line for the log.
 */
function provision_upgrade_page_compare($baseline, $now) {
  $result = array(
    'outcome' => 'pass',
    'failed' => array(),
    'unclear' => array(),
    'left_out' => array(),
    'summary' => '',
  );
  $names = array('home' => dt('home'), 'login' => dt('login'));
  $parts = array();
  $verdicts = array();
  foreach ($names as $page => $label) {
    $was = (is_array($baseline) && isset($baseline[$page])) ? $baseline[$page] : NULL;
    $is = (is_array($now) && isset($now[$page])) ? $now[$page] : NULL;
    $verdicts[$page] = _provision_upgrade_page_verdict($was, $is);
    $parts[] = dt('@page !now (was !was)', array('@page' => $label, '!now' => _provision_upgrade_page_says($is), '!was' => _provision_upgrade_page_says($was)));
  }
  $result['summary'] = implode(', ', $parts);
  if ($verdicts['home'][0] === 'skip') {
    $result['outcome'] = 'not_checked';
    return $result;
  }
  foreach ($verdicts as $page => $verdict) {
    if ($verdict[0] === 'fail') {
      $result['failed'][] = dt('the @page page !did (it !was before)', array(
        '@page' => $names[$page],
        '!did' => $verdict[1],
        '!was' => (_provision_upgrade_page_kind($baseline[$page]) === 'redirect')
          ? dt('answered @status to !location', array('@status' => $baseline[$page]['status'], '!location' => ($baseline[$page]['location'] === '') ? dt('nowhere') : $baseline[$page]['location']))
          : dt('answered @status', array('@status' => $baseline[$page]['status'])),
      ));
    }
    elseif ($verdict[0] === 'inconclusive') {
      $result['unclear'][] = $names[$page];
    }
    elseif ($verdict[0] === 'skip') {
      $result['left_out'][] = $names[$page];
    }
  }
  if (!empty($result['failed'])) {
    $result['outcome'] = 'fail';
  }
  elseif (!empty($result['unclear'])) {
    $result['outcome'] = 'inconclusive';
  }
  return $result;
}

/**
 * Read the site's two pages before a strict move.
 *
 * Called at the end of the migrate's validate, while the site still serves.
 * Kept in the process (validate and the command hook are one) for
 * provision_upgrade_page_check().
 *
 * @return array
 *   provision_upgrade_pages() of the current site.
 */
function provision_upgrade_page_baseline($target = NULL, $timeout = 30, $retry_wait = 10) {
  if (!is_array($target)) {
    $target = provision_upgrade_page_target();
  }
  $baseline = provision_upgrade_pages($target, $timeout, $retry_wait);
  drush_set_option('upgrade_page_baseline', $baseline);
  drush_log(dt('UPGRADE/BASELINE before the move: home !home, login !login.', array(
    '!home' => _provision_upgrade_page_says($baseline['home']),
    '!login' => _provision_upgrade_page_says($baseline['login']),
  )), 'ok');
  return $baseline;
}

/**
 * The page check of a strict move.
 *
 * Reads the site's home and login pages again and compares them with the
 * baseline taken before the move. The promise: the two pages must still
 * answer, as the site's own, as they did, with no new error. A page that
 * broke sets PROVISION_UPGRADE_PAGE_CHECK, which undoes the move. Two
 * outcomes go on with a warning: a page closed with no reply after the
 * retry (the flood limit on the login page does that, and it does not
 * exempt this server's own address), and a baseline that cannot be compared
 * with (it did not answer, or the name was not served by this site's vhost
 * here).
 *
 * @param string $uri
 *   The site's name.
 * @param array|null $baseline
 *   provision_upgrade_page_baseline()'s return.
 * @param array|null $target
 *   Where to ask; the current site's by default.
 *
 * @return bool
 *   FALSE when the check failed and the error is set.
 */
function provision_upgrade_page_check($uri, $baseline, $target = NULL, $timeout = 30, $retry_wait = 10) {
  if (!is_array($target)) {
    $target = provision_upgrade_page_target();
  }
  $home = (is_array($baseline) && isset($baseline['home'])) ? _provision_upgrade_page_kind($baseline['home']) : 'none';
  if ($home === 'none' || $home === 'foreign') {
    drush_log(dt('UPGRADE/PAGES not checked: before the move the home page of @uri could not be read as this site\'s own from this server (home was !home, login was !login), so there is nothing to compare with. Look at the site.', array(
      '@uri' => $uri,
      '!home' => _provision_upgrade_page_says(is_array($baseline) && isset($baseline['home']) ? $baseline['home'] : NULL),
      '!login' => _provision_upgrade_page_says(is_array($baseline) && isset($baseline['login']) ? $baseline['login'] : NULL),
    )), 'warning');
    return TRUE;
  }
  $result = provision_upgrade_page_compare($baseline, provision_upgrade_pages($target, $timeout, $retry_wait));
  if ($result['outcome'] === 'fail') {
    return drush_set_error('PROVISION_UPGRADE_PAGE_CHECK', dt('UPGRADE/PAGES !summary. After the move !failed: the move is undone and @uri stays on its old platform.', array(
      '!summary' => $result['summary'],
      '!failed' => implode('; ', $result['failed']),
      '@uri' => $uri,
    )));
  }
  if ($result['outcome'] === 'inconclusive') {
    drush_log(dt('UPGRADE/PAGES !summary. Inconclusive: the !pages page gave no reply after one retry, which is what the web server does to requests over its flood limit; the move goes on. Look at the site.', array(
      '!summary' => $result['summary'],
      '!pages' => implode(dt(' and the '), $result['unclear']),
    )), 'warning');
  }
  else {
    drush_log(dt('UPGRADE/PAGES !summary.', array('!summary' => $result['summary'])), 'ok');
  }
  if (!empty($result['left_out'])) {
    drush_log(dt('UPGRADE/PAGES the !pages page was left out of the check: before the move it could not be read as this site\'s own.', array('!pages' => implode(dt(' and the '), $result['left_out']))), 'warning');
  }
  return TRUE;
}

/**
 * Point a failed migrate's result at the site it keeps on its target.
 *
 * The last step of a roll-forward (see provision_migrate_failure_outcome()):
 * the site context is reloaded from the copy's drushrc.php, as a completed
 * migrate's post hook does, so the task's result carries the copy's
 * database, profile and packages; migrate_kept_on_target names the target
 * platform, which the front end checks before it records the site there. A
 * source database the retirement could not drop is named and left alone.
 *
 * @param string $platform
 *   The target platform's context name.
 */
function _provision_migrate_keep_on_target($platform) {
  $site_path = (string) drush_get_option('new_site_path', '');
  if ($site_path !== '' && is_file($site_path . '/drushrc.php')) {
    provision_reload_config('site', $site_path . '/drushrc.php');
  }
  $target = d($platform)->name;
  drush_set_option('migrate_kept_on_target', $target);
  $source = drush_get_option('provision_migrate_source_db', array());
  if (is_array($source) && !empty($source['db_name'])
    && d()->service('db')->database_exists($source['db_name'])) {
    drush_log(dt('The source database @db could not be dropped; it is left in place.', array('@db' => $source['db_name'])), 'warning');
  }
  drush_log(dt('The source was retired when the migrate failed: the site stays on @platform at @path, and its record follows it.', array('@platform' => $target, '@path' => $site_path)), 'warning');
}

/**
 * Whether a Restore's deploy had let the original site directory go.
 *
 * A deploy that replaces a site directory parks the original beside it as
 * <dir>.restore, swaps the copy in, and its CMS post hook removes the parked
 * original once the copy is in place. For a Restore (is_restore)
 * deploy_replaced_original is set just before that: from then on the
 * restored copy is all there is of the site, a step that fails afterwards
 * finds nothing to swap back, so the deploy's rollbacks keep the copy and
 * its database, and the Restore keeps them too. A Migrate onto a directory
 * that was there keeps the old rollback: what it parked was a leftover, and
 * the live site is the source.
 *
 * @param array|false|null $result
 *   A provision-deploy backend result, or NULL to ask the running deploy.
 *
 * @return bool
 *   The original was let go.
 */
function provision_deploy_replaced_original($result = NULL) {
  if ($result === NULL) {
    return (bool) drush_get_option('deploy_replaced_original', FALSE);
  }
  return is_array($result) && isset($result['context']) && is_array($result['context'])
    && !empty($result['context']['deploy_replaced_original']);
}

/**
 * Finish a Restore whose deploy had already replaced the site.
 *
 * Called from a Restore's failure branch when its deploy failed after it
 * let the original go (provision_deploy_replaced_original()): the restored
 * copy is the site, so the Restore finishes the way a successful one does,
 * a Verify writing the site's settings and vhost from the copy, instead of
 * putting back an original that is gone. The task stays failed. The site
 * context is reloaded from the copy, so the task's result names its
 * database; restore_kept_replaced keeps the safety copy taken before the
 * Restore (the pre rollbacks would remove it), keeps the http rollback from
 * rendering the vhost again from the pre-hook's disabled state, and tells
 * the front end to list the safety copy. The database the site ran on
 * before is named when it is still there.
 */
function _provision_restore_keep_replaced() {
  $old_db = (string) drush_get_option('db_name', '', 'site');
  drush_set_option('restore_kept_replaced', TRUE);
  // The pre-hook disabled the site in memory only; the copy is served.
  d()->site_enabled = TRUE;
  drush_log(dt('The restored copy had replaced the site before a later step of its deploy failed: it stays, and a Verify writes the site\'s settings and vhost from it.'), 'warning');
  provision_backend_invoke(d()->name, 'provision-verify');
  if (is_file(d()->site_path . '/drushrc.php')) {
    provision_reload_config('site', d()->site_path . '/drushrc.php');
  }
  if ($old_db !== '' && $old_db !== (string) drush_get_option('db_name', '', 'site')
    && d()->service('db')->database_exists($old_db)) {
    drush_log(dt('The database @db the site ran on before the Restore is left in place.', array('@db' => $old_db)), 'warning');
  }
}

/**
 * Remove a Restore's unused safety copy, or keep it when it is all that is
 * left of the site as it was before (_provision_restore_keep_replaced()).
 *
 * @param string $removed
 *   The success line of the removal.
 * @param string $failed
 *   The failure line of the removal.
 */
function _provision_restore_drop_safety_copy($removed, $failed) {
  $package = drush_get_option('backup_file');
  if (drush_get_option('restore_kept_replaced', FALSE)) {
    drush_log(dt('Kept the safety copy @path: it holds the site as it was before the Restore.', array('@path' => $package)), 'warning');
    return;
  }
  provision_file()->unlink($package)
    ->succeed($removed)
    ->fail($failed);
}

/**
 * Take a site out of the maintenance a failed Restore put it in.
 *
 * The pre hook disables the site in memory; its rollback runs before the
 * http one, which renders the vhost from that state. The main hook's failure
 * branches enable it again themselves, but a failure before them (the safety
 * copy) left the site on the disabled vhost. A kept restored copy is served
 * from the vhost its Verify wrote, which the http rollback leaves alone.
 *
 * @param string $settings_writer
 *   The settings writer of a CMS whose settings file carries the maintenance
 *   state, or '' for one whose vhost alone does.
 */
function _provision_restore_reenable_site($settings_writer = '') {
  if (d()->site_enabled || drush_get_option('restore_kept_replaced', FALSE)) {
    return;
  }
  d()->site_enabled = TRUE;
  if ($settings_writer !== '' && function_exists($settings_writer)) {
    call_user_func($settings_writer);
  }
}

/**
 * Read a kept restored copy's settings back into the task before it ends.
 *
 * The db post hook reads the site's drushrc.php back once the old database
 * is dropped. A Restore whose Verify failed after its deploy came through
 * never runs it, so the task's result still named the database the site ran
 * on before, and the panel recorded that. Never before the post phase: its
 * drop takes the database this context names. The old database is named
 * when it is still there.
 */
function _provision_restore_kept_reload() {
  if (!drush_get_option('restore_kept_replaced', FALSE) || !is_file(d()->site_path . '/drushrc.php')) {
    return;
  }
  $old_db = (string) drush_get_option('db_name', '', 'site');
  provision_reload_config('site', d()->site_path . '/drushrc.php');
  if ($old_db !== '' && $old_db !== (string) drush_get_option('db_name', '', 'site')
    && d()->service('db')->database_exists($old_db)) {
    drush_log(dt('The database @db the site ran on before the Restore is left in place.', array('@db' => $old_db)), 'warning');
  }
}

/**
 * Finish what an extension retires in its own migrate post hook.
 *
 * A roll-forward completes provision's own retirement only, and a post phase
 * that stopped early never reached the post hooks sorting after the failing
 * one. The HTTP basic authentication extension removes a renamed site's
 * old-name password file in its post hook: this does it for a rename through
 * the extension's own helper, which keeps a file a site vhost still serves
 * and removes nothing that is already gone.
 *
 * @param string|null $new_name
 *   The migrate's new name, NULL for a same-name move.
 */
function _provision_migrate_retire_extras($new_name) {
  if (!is_null($new_name) && ($new_name != d()->name) && d($new_name)->uri != d()->uri
    && function_exists('_http_basic_auth_retire_file')) {
    _http_basic_auth_retire_file(d());
  }
}

/**
 * Whether a failed Migrate's backend result leaves the site on its target.
 *
 * For the caller of a provision-migrate that failed: TRUE when its rollback
 * finished it forward (migrate_kept_on_target names $target), and when the
 * process died (DRUSH_NOT_COMPLETED: a PHP fatal runs no rollback, but the
 * result still carries every option set so far) after a completed deploy,
 * once a post hook had begun to retire the source: the site's alias and
 * vhost already name the target then, and its record must follow them
 * there. A process that failed normally and reports no kept flag rolled the
 * site back itself; one that left no result proves nothing.
 *
 * @param array|false $result
 *   The provision-migrate backend result.
 * @param string $target
 *   The target platform's context name.
 *
 * @return bool
 *   The site stays on $target.
 */
function provision_migrate_result_kept_on_target($result, $target) {
  if (!is_array($result) || !isset($result['context']) || !is_array($result['context'])) {
    return FALSE;
  }
  $context = $result['context'];
  if (!empty($context['migrate_kept_on_target'])) {
    return $context['migrate_kept_on_target'] === $target;
  }
  return !empty($context['migrate_source_retiring']) && !empty($context['migrate_target_deployed'])
    && isset($result['error_log']['DRUSH_NOT_COMPLETED']);
}

/**
 * Remove the yml file site:alias-convert wrote for one drushrc alias.
 *
 * The converter files an alias under its last label as the environment, in a
 * file named after the rest with dots turned to dashes (example.com: the
 * 'com' environment of example.site.yml), so two aliases that differ only in
 * the last label share one file, and so do a.b.com and a-b.com. The file
 * goes, with its checksum, only when it holds this alias alone and is what
 * the converter wrote (its recorded checksum matches); anything else is left
 * to a rebuild of the whole store.
 *
 * @param string $sites
 *   The yml alias store.
 * @param string $uri
 *   The alias name, without its '@'.
 *
 * @return bool
 *   TRUE when no such file is left: there was none, or it was removed.
 */
function _provision_drush10_alias_twin_remove($sites, $uri) {
  $location = $uri;
  $env = 'dev';
  if (preg_match('/^(.*)\.([^.]+)$/', $uri, $m)) {
    $location = $m[1];
    $env = $m[2];
  }
  $location = strtr($location, '.', '-');
  $file = $sites . '/' . $location . '.site.yml';
  $checksum = $sites . '/.checksums/' . $location . '.site.md5';
  if (!file_exists($file) && !is_link($file)) {
    return TRUE;
  }
  if (is_link($file) || !is_file($file) || !is_file($checksum)) {
    return FALSE;
  }
  $contents = file_get_contents($file);
  $recorded = file_get_contents($checksum);
  if (!is_string($contents) || !is_string($recorded)
    || md5($contents) !== trim(preg_replace('/^#.*/m', '', $recorded))) {
    return FALSE;
  }
  // Environments are the top-level keys of the converter's YAML dump.
  if (!preg_match_all('/^([^\s#][^:]*):\s*$/m', $contents, $keys)) {
    return FALSE;
  }
  $envs = array_map(function ($key) {
    return trim($key, "'\"");
  }, $keys[1]);
  if ($envs !== array($env)) {
    return FALSE;
  }
  // a.b.com and a-b.com share this file name: it must be this alias's record.
  if (!preg_match('/^\s+uri:\s*[\'"]?' . preg_quote($uri, '/') . '[\'"]?\s*$/m', $contents)) {
    return FALSE;
  }
  foreach (array($file, $checksum) as $path) {
    provision_file()->unlink($path)
      ->succeed('Removed @path of the unfinished site')
      ->fail('Could not remove @path of the unfinished site');
  }
  return !file_exists($file);
}

/**
 * Record the site directory a clone, migrate or restore deploys into.
 *
 * Called right before the deploy is invoked, under the option $option;
 * provision_target_copy_deployed() adds what the deploy reports, and the
 * command's rollback hands both to provision_remove_unfinished_target_copy().
 * Only a directory that does not exist yet becomes the deploy's own: onto an
 * existing one the deploy extracts beside it (<dir>.restore) and swaps, and
 * its own rollback swaps back. The existing directory's inode and mtime are
 * kept, which a rename does not change (a removed directory's inode can come
 * back on a new one, its mtime not), so a rollback that has to do the swap
 * back itself can tell which of the two directories was there before.
 *
 * @param string $option
 *   The option the record is kept in.
 * @param string $root
 *   The target platform root.
 * @param string $uri
 *   The uri of the site the deploy builds.
 * @param string $db_server
 *   The db server context its database is created on.
 */
function provision_target_copy_probe($option, $root, $uri, $db_server) {
  $path = provision_auto_fix_platform_root($root) . '/sites/' . ltrim((string) $uri, '@');
  $preexisted = file_exists($path) || is_link($path);
  $original = $preexisted && is_dir($path) && !is_link($path);
  drush_set_option($option, array(
    'site_path' => $path,
    'preexisted' => $preexisted ? 1 : 0,
    'inode' => $original ? (int) fileinode($path) : 0,
    'mtime' => $original ? (int) filemtime($path) : 0,
    'restore_preexisted' => (file_exists($path . '.restore') || is_link($path . '.restore')) ? 1 : 0,
    'db_server' => is_string($db_server) ? $db_server : '',
    'db_name' => '',
    'db_user' => '',
  ));
}

/**
 * The database a site directory names, read from its own files.
 *
 * settings.php when it holds literal credentials, then the directory's own
 * drushrc.php, then a foreign CMS's config. That config can sit behind a link
 * a restored copy shares with the original (Textpattern's private/), so it
 * comes last: the drushrc.php of each directory is its own.
 *
 * @param string $dir
 *   Absolute path of the site directory.
 *
 * @return array
 *   array('db_name' => string, 'db_host' => string), empty strings when
 *   nothing names a database.
 */
function _provision_target_copy_parse_db($dir) {
  $parsed = _provision_leftover_parse_settings($dir);
  if ($parsed['db_name'] === '') {
    $parsed = _provision_leftover_parse_drushrc($dir, $parsed);
  }
  if ($parsed['db_name'] === '') {
    $parsed = _provision_leftover_parse_foreign_cms($dir);
  }
  return $parsed;
}

/**
 * Put back the directory a replacing deploy swapped out, when it could not.
 *
 * A deploy onto an existing site directory extracts its copy into
 * <dir>.restore and then swaps the two. A deploy that died leaves either
 * state; the inode and mtime recorded by provision_target_copy_probe() say
 * which directory was there before, and only then is anything moved.
 *
 * @param array $record
 *   The probe's record.
 * @param bool $swapped
 *   Set to TRUE when the original was moved back into place.
 *
 * @return string
 *   The path of the deploy's copy, back beside the original as
 *   <dir>.restore, or '' when the state is not the probe's own.
 */
function _provision_target_copy_swap_back($record, &$swapped) {
  $swapped = FALSE;
  $path = $record['site_path'];
  $restore = $path . '.restore';
  if (empty($record['inode']) || !empty($record['restore_preexisted'])) {
    return '';
  }
  if (is_link($path) || is_link($restore) || !is_dir($path) || !is_dir($restore)) {
    return '';
  }
  $mtime = isset($record['mtime']) ? (int) $record['mtime'] : 0;
  clearstatcache();
  if ((int) fileinode($path) === (int) $record['inode'] && (int) filemtime($path) === $mtime) {
    // Never swapped: the extraction beside the original is the copy.
    return $restore;
  }
  if ((int) fileinode($restore) !== (int) $record['inode'] || (int) filemtime($restore) !== $mtime) {
    return '';
  }
  $swapped = (bool) provision_file()->switch_paths($restore, $path)
    ->succeed('Put @path2 that was there before this task back in place.')
    ->fail('Could not put @path2 that was there before this task back in place.')
    ->status();
  clearstatcache();
  if (!$swapped || (int) fileinode($path) !== (int) $record['inode']) {
    $swapped = FALSE;
    return '';
  }
  return $restore;
}

/**
 * Keep the database the deploy reports for the site it built.
 *
 * The deploy runs as its own process and picks the database name and user
 * itself. Its backend result carries them in 'context' -- also from a
 * process that died on a PHP fatal, whose Drush shutdown still reports. No
 * result (a killed process) leaves them unknown, and then no database is
 * dropped for the copy.
 */
function provision_target_copy_deployed($option, $deploy_result) {
  $record = drush_get_option($option, NULL);
  if (!is_array($record)) {
    return;
  }
  if (is_array($deploy_result) && isset($deploy_result['context']) && is_array($deploy_result['context'])) {
    foreach (array('db_name', 'db_user') as $key) {
      $value = isset($deploy_result['context'][$key]) ? $deploy_result['context'][$key] : '';
      $record[$key] = (is_string($value) && preg_match('/^[A-Za-z0-9_]+$/', $value)) ? $value : '';
    }
  }
  drush_log(dt('The deploy reported database @db for @path.', array('@db' => $record['db_name'] === '' ? '(none)' : $record['db_name'], '@path' => $record['site_path'])), 'info');
  drush_set_option($option, $record);
}

/**
 * Remove the site copy a failed clone, migrate or restore left on its target.
 *
 * A deploy that fails removes its own half-built site: its rollback deletes
 * the directory it extracted, swaps a replaced one back and drops the
 * database it created. A deploy that dies on a PHP fatal -- a module whose
 * code does not load on the target's core -- runs no rollback at all, and a
 * deploy that completed is not rolled back when a later step of the task
 * fails. The copy then stayed with its database: on a new directory, a site
 * directory no site record points at, which keeps the platform from ever
 * counting as single-client; on a replaced one (a restore), the copy in the
 * site's place and the original beside it.
 *
 * The directory goes only when the probe found it absent before the deploy;
 * a directory that was there is never removed, and when the deploy swapped
 * its copy in, the original is put back first (see
 * _provision_target_copy_swap_back()) and the copy beside it goes instead.
 * The database goes only when every source agrees it is the copy's own: the
 * deploy reported it, the copy's settings name it, it is not the source
 * site's, no other site directory on the target platform names it, and it is
 * not a system database; anything short of that names it in a warning and
 * leaves it. The copy's records in the target's sites.php stay: a clone or
 * rename deploys its new name with no host aliases (a Backdrop one leaves
 * only its self-map), and a same-name move leaves the source's own records;
 * they map to a directory that is gone, which Drupal and Backdrop ignore, and
 * a deploy, install, verify or delete of that uri on that platform rewrites
 * them. Removing them from here would render the store with the source as
 * d()'s root.
 *
 * @param string $option
 *   The option provision_target_copy_probe() recorded under.
 * @param string $after_swap_back
 *   A function to run once a replaced original is back in place, before the
 *   database is judged: a CMS whose copy shares a file with the original
 *   through a link re-renders it there.
 */
function provision_remove_unfinished_target_copy($option, $after_swap_back = '') {
  $record = drush_get_option($option, NULL);
  // Unrecorded: the task failed before its deploy.
  if (!is_array($record) || empty($record['site_path'])) {
    return;
  }
  $path = $record['site_path'];
  if (!empty($record['preexisted'])) {
    // The deploy replaced an existing directory; the copy is the one beside
    // it once the original is back.
    $swapped = FALSE;
    $copy = _provision_target_copy_swap_back($record, $swapped);
    if ($copy === '') {
      drush_log(dt('The site directory @path existed before this task and is left in place.', array('@path' => $path)), 'notice');
      return;
    }
    if ($swapped && is_string($after_swap_back) && $after_swap_back !== '' && function_exists($after_swap_back)) {
      call_user_func($after_swap_back);
    }
    $path = $copy;
  }
  // Gone already: the deploy's own rollback removed it, with its database.
  if (is_link($path) || !is_dir($path)) {
    return;
  }

  // The database leg is decided before the directory goes (the parse needs it).
  $parsed = _provision_target_copy_parse_db($path);
  $reported = isset($record['db_name']) ? $record['db_name'] : '';
  // The source site's own credentials: its loaded site context and its
  // settings on disk.
  $source_dbs = array();
  $source_db = drush_get_option('db_name', '', 'site');
  if (is_string($source_db) && $source_db !== '') {
    $source_dbs[] = $source_db;
  }
  $source_parsed = _provision_target_copy_parse_db(d()->site_path);
  if ($source_parsed['db_name'] !== '') {
    $source_dbs[] = $source_parsed['db_name'];
  }
  $source_user = drush_get_option('db_user', '', 'site');
  // A copy built on another db server (a migrate with a new one) may carry the
  // source's database name there: that name guards the source's server only.
  $source_server = isset(d()->options['db_server']) && is_string(d()->options['db_server']) ? ltrim(d()->options['db_server'], '@') : '';
  $copy_server = isset($record['db_server']) ? ltrim($record['db_server'], '@') : '';
  $other_server = ($source_server !== '' && $copy_server !== '' && $source_server !== $copy_server);
  $drop = FALSE;
  $why = '';
  if ($parsed['db_name'] === '') {
    // The copy names no database: nothing to decide.
  }
  elseif ($reported === '') {
    $why = dt('the deploy did not report the database it created');
  }
  elseif ($parsed['db_name'] !== $reported) {
    $why = (!$other_server && in_array($reported, $source_dbs, TRUE))
      ? dt('the deploy reported another database')
      : dt('the deploy reported @db', array('@db' => $reported));
  }
  elseif (empty($source_dbs) && !$other_server) {
    $why = dt('the source site database is not known');
  }
  elseif (!$other_server && in_array($reported, $source_dbs, TRUE)) {
    $why = dt('it is the source site database');
  }
  elseif (in_array(strtolower($reported), array('mysql', 'information_schema', 'performance_schema', 'sys', 'test'), TRUE)) {
    $why = dt('it is a system database');
  }
  elseif ($holder = _provision_leftover_db_in_use(dirname(dirname($path)), basename($path), $reported)) {
    $why = dt('sites/@holder names it too', array('@holder' => $holder));
  }
  else {
    $drop = TRUE;
  }
  if ($drop) {
    // The user's grants go with the database, never a source site's user.
    $user = isset($record['db_user']) ? $record['db_user'] : '';
    if ($user === $source_user && !$other_server) {
      $user = '';
    }
    // Cleanup, never the rollback's verdict: keep the task's error state as
    // it was around the drop (see drush_provision_leftover_purge()).
    $pre_error = drush_get_context('DRUSH_ERROR_CODE', DRUSH_SUCCESS);
    _provision_leftover_drop_db($reported, $parsed['db_host'], $record['db_server'], $user);
    drush_set_context('DRUSH_ERROR_CODE', $pre_error);
  }
  elseif ($why !== '') {
    // Name the database the copy has, never one of the source's: a name the
    // deploy confirmed on another server is its own there; a name only read
    // from the copy may still be the source's, carried in by the archive.
    $named = '';
    foreach (array($reported, $parsed['db_name']) as $candidate) {
      if ($candidate === '') {
        continue;
      }
      $confirmed_elsewhere = $other_server && $candidate === $reported;
      if ($confirmed_elsewhere || !in_array($candidate, $source_dbs, TRUE)) {
        $named = $candidate;
        break;
      }
    }
    if ($named !== '') {
      drush_log(dt('Database @db of the unfinished copy is left in place on @server: @why.', array('@db' => $named, '@server' => $record['db_server'], '@why' => $why)), 'warning');
    }
    else {
      drush_log(dt('The database of the unfinished copy is not known (@why); check for an unused database this task created.', array('@why' => $why)), 'warning');
    }
  }

  _provision_recursive_delete($path);
  clearstatcache();
  if (is_dir($path)) {
    drush_log(dt('Could not remove @path, the unfinished copy this task left on its target platform.', array('@path' => $path)), 'warning');
    return;
  }
  d()->service('http')->sync($path);
  drush_log(dt('Removed @path, the unfinished copy this task left on its target platform.', array('@path' => $path)), 'ok');
}

/**
 * Name a leftover DisAutoUpDb control file, which no deploy honours any more.
 *
 * ~/static/control/DisAutoUpDb.info (every site) and <uri>_DisAutoUpDb.info
 * (one site) once made the deploy skip its updatedb, for accounts that ran the
 * updates by hand while they were unreliable in Aegir. Retired: the deploy
 * always applies the database updates. A skipped update cannot survive a move
 * onto newer core anyway -- the deploy's own cache rebuild meets the old
 * schema (a Drupal 10 site moved onto 11.3 fails on router.alias) and the task
 * rolls back. The file changes nothing; it is only named so it can go.
 */
function provision_report_retired_updatedb_controls($uri) {
  $control = d('@server_master')->aegir_root . '/static/control/';
  foreach (array($control . 'DisAutoUpDb.info', $control . $uri . '_DisAutoUpDb.info') as $path) {
    if (is_file($path)) {
      drush_log(dt('DRUSH/CTRL/UPDATEDB the retired control file @path is ignored: the deploy always runs the database updates, and the file can be deleted', array('@path' => $path)), 'notice');
    }
  }
}

/**
 * Name the error that has already failed this task, in one line.
 *
 * Once an error is set, Drush 8's drush_bootstrap() runs no bootstrap phase
 * and returns FALSE without trying. A deploy whose updatedb, or another step
 * before its closing FULL bootstrap, has failed (a child's error is relayed
 * into this process by the integrated backend invoke) therefore never tries
 * that bootstrap; the deploys name the earlier error rather than report a
 * bootstrap that failed. The first error recorded is the earliest; only the
 * first line of its first message is kept, because Drush's database error
 * goes on with the connection details.
 *
 * @return string
 *   "<error code>: <first line>", the code alone when the message is empty,
 *   or '' when no error is set.
 */
function provision_earlier_error() {
  if (!drush_get_error()) {
    return '';
  }
  $log = drush_get_error_log();
  if (!is_array($log) || empty($log)) {
    return '';
  }
  $messages = reset($log);
  $code = (string) key($log);
  $first = is_array($messages) ? reset($messages) : $messages;
  if (!is_scalar($first) && !(is_object($first) && method_exists($first, '__toString'))) {
    $first = '';
  }
  $lines = explode("\n", trim((string) $first));
  $line = trim($lines[0]);
  return $line === '' ? $code : $code . ': ' . $line;
}

/**
 * Report a failed tar run in tar's own words.
 *
 * Drush captures a command's output all along but prints it only under
 * --debug, so every archive failure -- a backup's `tar c`, a deploy's `tar x`
 * -- reached the task log as a bare "could not" line. "file changed as we
 * read it", "Cannot open: Permission denied" and "No space left on device"
 * each ask for a different remedy; a 442-second extraction that died on a
 * full disk read exactly like a corrupt archive. Trimmed, empty lines and the
 * closing "Exiting with failure status" summary dropped (the exit code said
 * that already), capped so a disk-full run that fails every remaining member
 * cannot flood the log.
 *
 * @param $output
 *   The captured lines, drush_shell_exec_output() taken right after the run
 *   (any later shell call overwrites that buffer).
 * @param $prefix
 *   Names the run in each logged line, e.g. 'Extraction error'.
 * @param $type
 *   The drush_log type, 'error' unless the caller tolerates the failure.
 * @param $cap
 *   Lines logged before the rest is summarised as a count.
 *
 * @return
 *   The first reported line, for the failure message; '' when tar said nothing.
 */
function provision_log_tar_output($output, $prefix, $type = 'error', $cap = 20) {
  $lines = array();
  if (is_array($output)) {
    foreach ($output as $line) {
      $line = trim($line);
      if ($line === '' || strpos($line, 'Exiting with failure status') !== FALSE) {
        continue;
      }
      $lines[] = $line;
    }
  }
  $shown = 0;
  foreach ($lines as $line) {
    if ($shown >= $cap) {
      drush_log(dt('... and @n more lines from tar not shown', array('@n' => count($lines) - $shown)), $type);
      break;
    }
    drush_log(dt('@prefix: @l', array('@prefix' => $prefix, '@l' => $line)), $type);
    $shown++;
  }
  return empty($lines) ? '' : $lines[0];
}

/**
 * The account's own folders behind a site's files and private links.
 *
 * A site's files and private are links into the account's files store, and a
 * backup that carries the site's files packs the folder each one leads to in
 * place of the link: with the two links alone it could not restore the site.
 * Only a folder of the account's own store counts, the one in its home or the
 * one on attached storage (_provision_drupal_in_own_store()); a folder shared
 * between two sites of the account is in that store too. A link that leads
 * anywhere else, or nowhere, is not listed: it stays a link. A files or
 * private that is a plain folder is not listed either, as it lies in the site
 * folder itself.
 *
 * The archive and the disk space check both take their folders from here, so
 * the two cannot differ.
 *
 * @param $site_path
 *   The site folder.
 *
 * @return
 *   An array with 'files', 'private', both or neither as keys, each with the
 *   folder its link was resolved to.
 */
function provision_site_own_stores($site_path) {
  $aegir_root = d('@server_master')->aegir_root;
  $stores = array();
  clearstatcache(TRUE);
  foreach (array('files', 'private') as $name) {
    $link = rtrim($site_path, '/') . '/' . $name;
    if (!is_link($link)) {
      continue;
    }
    $folder = realpath($link);
    if ($folder !== FALSE && is_dir($folder) && _provision_drupal_in_own_store($folder, $aegir_root)) {
      $stores[$name] = $folder;
    }
  }
  return $stores;
}

/**
 * The content folders of a site that an archive of it does not hold.
 *
 * Such a folder is a link to a place outside the site that is not one of the
 * stores packed with it, or to a place that is not there. The archive keeps
 * the link alone, and a site made from the archive would use the same folder
 * as the site it was made from. A relative link to a place the archive holds
 * is not listed.
 *
 * @param $site_path
 *   The site folder.
 * @param $stores
 *   The folders packed in place of their links (provision_site_own_stores()).
 * @param $folders
 *   The content folders to look at, relative to the site folder.
 * @param $copy
 *   TRUE for an archive a second site is made from. A link that leaves the
 *   site folder and comes back to it by the site's name (../<site>/media)
 *   leads to this site from there too, so it is listed.
 *
 * @return
 *   An array: folder => what its link says.
 */
function provision_site_folders_elsewhere($site_path, $stores, $folders = array('files', 'private'), $copy = FALSE) {
  $site_path = rtrim($site_path, '/');
  list($roots, $names) = _provision_backup_roots($site_path, $stores);
  $elsewhere = array();
  foreach ($folders as $name) {
    if (isset($stores[$name]) || !is_link($site_path . '/' . $name)) {
      continue;
    }
    $target = (string) readlink($site_path . '/' . $name);
    if (!_provision_backup_link_holds($roots, $names, '.', $name, $target, $copy)) {
      $elsewhere[$name] = $target;
    }
  }
  return $elsewhere;
}

/**
 * Refuse to make a second site that would share a folder with the first.
 *
 * For every task that makes a copy of a site (Clone, and the upgrades that
 * leave the site in place): its archive keeps a link to a folder elsewhere as
 * a link (provision_site_folders_elsewhere()), so what is added, changed or
 * deleted in one site would be so in the other. Called from the task's
 * validate, before it changes anything.
 *
 * A Backup is not refused, it names the folder in its log. A Migrate and a
 * Rename move one site and leave no second one.
 *
 * @param $task
 *   The task's name, for the message.
 * @param $folders
 *   The content folders to look at, relative to the site folder.
 *
 * @return
 *   TRUE when the task may go on, FALSE when it was refused.
 */
function provision_refuse_folder_elsewhere($task, $folders = array('files', 'private')) {
  if (d()->type !== 'site' || provision_is_hostmaster_site()) {
    return TRUE;
  }
  $site_path = rtrim(d()->site_path, '/');
  $elsewhere = provision_site_folders_elsewhere($site_path, provision_site_own_stores($site_path), $folders, TRUE);
  foreach ($elsewhere as $name => $target) {
    $args = array('@path' => $site_path . '/' . $name, '@target' => _provision_backup_log_name($target), '@task' => $task);
    if (is_dir($site_path . '/' . $name)) {
      drush_set_error('PROVISION_FOLDER_ELSEWHERE', dt('@path is a link to @target. The @task copies the link, not what it leads to, so the new site would use the same folder as this one. Put the folder itself in the place of the link, then run the task again.', $args));
    }
    else {
      drush_set_error('PROVISION_FOLDER_ELSEWHERE', dt('@path is a link to @target, and there is no folder at that place now. The @task copies the link, not what it leads to, so the new site would have no such folder, or use the same one as this site. Make the storage it leads to available, or put the folder itself in the place of the link, then run the task again.', $args));
    }
  }
  return empty($elsewhere);
}

/**
 * Whether a backup in this mode packs the site's own files and private
 * folders in place of their links (provision_site_own_stores()).
 *
 * The two modes that carry the site's files always do. Every other backup
 * keeps the links, unless /data/conf/dereference_backups.conf asks for the
 * content there too; /data/conf/force_symlinks.conf overrules that one.
 */
function provision_backup_packs_stores($backup_mode) {
  if ($backup_mode == 'site_files_with_mysqldump' || $backup_mode == 'site_files_without_db_backup') {
    return TRUE;
  }
  return is_file('/data/conf/dereference_backups.conf') && !is_file('/data/conf/force_symlinks.conf');
}

/**
 * Clear an exclude.tag that a run cut short left at the top of a folder this
 * backup packs: with it there, the archive would hold the folder empty.
 *
 * Each mode leaves out folders of its own, so a run of one mode can leave its
 * tag where no other mode looks: $tagged is the list of every mode of the
 * site's family. The folders this run leaves out get their tags after this,
 * over whatever is there.
 *
 * @param $site_path
 *   The site folder.
 * @param $stores
 *   The folders packed in place of their links (provision_site_own_stores()).
 * @param $tagged
 *   The folders any mode leaves out, relative to the site folder
 *   ('./modules'). The files and private folders are always looked at.
 * @param $own
 *   Those this backup leaves out, with everything in them.
 */
function provision_backup_clear_left_tags($site_path, $stores, $tagged = array(), $own = array()) {
  $left_out = array_keys(provision_backup_walked_dirs($site_path, $own, $stores));
  $dirs = array_unique(array_merge(array('./files', './private'), $tagged));
  foreach (provision_backup_walked_dirs($site_path, $dirs, $stores) as $dir => $folder) {
    foreach ($left_out as $out) {
      if (strpos($dir . '/', $out . '/') === 0) {
        continue 2;
      }
    }
    $tag = $folder . '/exclude.tag';
    clearstatcache(TRUE, $tag);
    if (is_link($tag) || !is_file($tag)) {
      continue;
    }
    @unlink($tag);
    clearstatcache(TRUE, $tag);
    if (is_file($tag)) {
      drush_log(dt('Could not remove @tag, which an earlier backup left behind: the @name folder is EMPTY in this backup. Remove that file by hand and take the backup again.', array('@tag' => $tag, '@name' => substr($dir, 2))), 'warning');
    }
  }
}

/**
 * Those of a backup's left-out folders that its archive would walk.
 *
 * Only a folder tar walks needs the exclude.tag that leaves its content out.
 * One behind a link the archive keeps as a link does not, and whatever that
 * link leads to is not the site's to write a tag into.
 *
 * @param $site_path
 *   The site folder.
 * @param $dirs
 *   The folders to leave out, relative to it ('./files/css').
 * @param $stores
 *   The folders packed in place of their links (provision_site_own_stores()),
 *   or an empty array when the archive keeps the links.
 *
 * @return
 *   An array of the folders that are there and are walked: './files/css' =>
 *   its absolute path, in the store when files is packed from there.
 */
function provision_backup_walked_dirs($site_path, $dirs, $stores) {
  $walked = array();
  foreach ($dirs as $dir) {
    $name = '.';
    $at = rtrim($site_path, '/');
    foreach (explode('/', $dir) as $part) {
      if ($part === '' || $part === '.') {
        continue;
      }
      $name .= '/' . $part;
      $at .= '/' . $part;
      if (is_link($at)) {
        $top = substr($name, 2);
        if (!isset($stores[$top])) {
          continue 2;
        }
        $at = $stores[$top];
      }
    }
    if (is_dir($at)) {
      $walked[$name] = $at;
    }
  }
  return $walked;
}

/**
 * The packed folders as tar and find are given them: 'files' => '/./<folder>',
 * 'private' => '/././<folder>'.
 *
 * Each is spelled with one more '/.' than the one before. The two can be the
 * same folder, or one can lie in the other, and the spelling is what tells
 * which of them a path was reached through.
 */
function _provision_backup_store_operands($stores) {
  $operands = array();
  $spell = '';
  foreach ($stores as $name => $folder) {
    $spell .= '/.';
    $operands[$name] = $spell . $folder;
  }
  return $operands;
}

/**
 * The tar command that archives a site folder, run from inside it.
 *
 * No link is ever followed. Each folder in $stores is packed under the name
 * of its link, ./files/... or ./private/..., from the path it was resolved
 * to, so a link changed after that is not read again. Link targets are stored
 * untouched (the S flag), a hard link inside a store keeps its partner, and
 * every member name starts with ./ as the Restore and Clone tasks expect.
 *
 * @param $backup_file
 *   The archive; its suffix picks the compression.
 * @param $stores
 *   The folders packed in place of their links (provision_site_own_stores()),
 *   or an empty array to keep the links. Their paths hold only letters,
 *   digits, '.', '_', '/' and '-', so a dot is all there is to escape.
 *
 * @return
 *   The command, with one %s for the archive's path.
 */
function provision_backup_tar_command($backup_file, $stores) {
  $compress = '';
  if (substr($backup_file, -2) == 'gz') {
    $compress = ' -z';
  }
  elseif (substr($backup_file, -3) == 'bz2') {
    $compress = ' -j';
  }
  elseif (substr($backup_file, -2) == 'xz') {
    $compress = ' -J';
  }
  elseif (substr($backup_file, -3) == 'lz4') {
    $compress = ' -I lz4';
  }
  elseif (substr($backup_file, -3) == 'zst') {
    $compress = ' -I zstd';
  }
  $command = 'tar -c -p' . $compress . ' -f %s --exclude-tag=exclude.tag';
  $operands = _provision_backup_store_operands($stores);
  if ($operands) {
    $command .= ' -P';
    foreach ($operands as $name => $operand) {
      $command .= " --transform='s,^" . str_replace('.', '\.', $operand) . '(/|$),./' . $name . "\\1,xS'";
    }
    $command .= ' --anchored';
    foreach (array_keys($operands) as $name) {
      $command .= ' --exclude=./' . $name;
    }
  }
  return $command . ' .' . ($operands ? ' ' . implode(' ', $operands) : '');
}

/**
 * The folders an archive is made of, for a look at the links in them.
 *
 * @return
 *   Two arrays with the same keys, the start points of a search run in the
 *   site folder: the folder each one is, and its name in the archive.
 */
function _provision_backup_roots($site_path, $stores) {
  $roots = array('.' => realpath($site_path));
  $names = array('.' => '.');
  foreach (_provision_backup_store_operands($stores) as $name => $operand) {
    $roots[$operand] = $stores[$name];
    $names[$operand] = './' . $name;
  }
  return array($roots, $names);
}

/**
 * Name in the task log the links an archive keeps as links.
 *
 * For a backup that packs the site's files (provision_backup_packs_stores()).
 * A relative link that leads to a place in the same packed folder is not
 * named, nor is one that leads to another packed folder by a path the archive
 * holds as well (themes/x/logo.png to ../../files/logo.png): both work in the
 * archive as they do on the site. What any other link leads to is not in the
 * archive, and the owner of the site is told so. The archive does not depend
 * on this list. A whole content folder that is such a link has a line of its
 * own, which stands also when the search for the others fails.
 *
 * @param $site_path
 *   The site folder.
 * @param $stores
 *   The folders packed in place of their links (provision_site_own_stores()).
 * @param $walked
 *   The folders left out (provision_backup_walked_dirs()): a link in there is
 *   in no archive.
 * @param $folders
 *   The site's content folders (provision_site_folders_elsewhere()).
 * @param $cap
 *   Links named before the rest is given as a count.
 *
 * @return
 *   How many links there are to name, or FALSE when they could not be listed.
 */
function provision_backup_log_kept_links($site_path, $stores, $walked, $folders = array('files', 'private'), $cap = 20) {
  $site_path = rtrim($site_path, '/');
  $operands = _provision_backup_store_operands($stores);
  list($roots, $names) = _provision_backup_roots($site_path, $stores);
  $prune = array();
  $kept = array();
  $count = 0;
  foreach (provision_site_folders_elsewhere($site_path, $stores, $folders) as $name => $target) {
    drush_log(dt('BACKUP/FOLDER This backup does not hold the site\'s @name folder: it is a link to @target, and what it leads to is not in this backup.', array('@name' => $name, '@target' => _provision_backup_log_name($target))), 'warning');
    $count++;
  }
  foreach (array_unique(array_merge(array_keys($stores), $folders)) as $name) {
    if (is_link($site_path . '/' . $name)) {
      $prune[] = './' . $name;
    }
  }
  foreach (array_keys($walked) as $dir) {
    $parts = explode('/', $dir, 3);
    $rest = isset($parts[2]) ? '/' . $parts[2] : '';
    $prune[] = isset($operands[$parts[1]]) ? $operands[$parts[1]] . $rest : $dir;
  }
  $command = 'timeout 300 find -P';
  foreach (array_keys($roots) as $start) {
    $command .= ' ' . escapeshellarg($start);
  }
  $command .= ' -ignore_readdir_race';
  if ($prune) {
    $tests = array();
    foreach ($prune as $path) {
      $tests[] = '-path ' . escapeshellarg(_provision_glob_quote($path));
    }
    $command .= ' \( ' . implode(' -o ', $tests) . ' \) -prune -o';
  }
  $command .= " -type l -printf '%H\\0%P\\0%l\\0'";
  // Read as a stream: a name may hold anything but a NUL, a newline too.
  $pipes = array();
  $proc = proc_open($command, array(0 => array('file', '/dev/null', 'r'), 1 => array('pipe', 'w'), 2 => array('file', '/dev/null', 'w')), $pipes, $site_path);
  $rc = -1;
  $left = '';
  $more = 0;
  $record = array();
  if (is_resource($proc)) {
    while (!feof($pipes[1])) {
      $parts = explode("\0", $left . fread($pipes[1], 65536));
      $left = array_pop($parts);
      foreach ($parts as $part) {
        $record[] = $part;
        if (count($record) < 3) {
          continue;
        }
        list($start, $path, $target) = $record;
        $record = array();
        if (!isset($roots[$start]) || _provision_backup_link_holds($roots, $names, $start, $path, $target)) {
          continue;
        }
        $count++;
        if (count($kept) < $cap) {
          $kept[] = array($names[$start] . '/' . $path, $target);
        }
        else {
          $more++;
        }
      }
    }
    fclose($pipes[1]);
    $rc = proc_close($proc);
  }
  if ($rc !== 0 || $left !== '' || $record) {
    drush_log(dt('BACKUP/LINKS the links in this site were not listed (@why). The backup goes on: a link in it is kept as a link, and what it leads to outside the site\'s own files is not in this backup.', array('@why' => ($rc === 124) ? dt('the search ran out of time') : dt('the search failed'))), 'warning');
    return FALSE;
  }
  foreach ($kept as $link) {
    drush_log(dt('BACKUP/LINKS @path -> @target is kept as a link; what it leads to is not in this backup', array('@path' => _provision_backup_log_name($link[0]), '@target' => _provision_backup_log_name($link[1]))), 'warning');
  }
  if ($more > 0) {
    drush_log(dt('BACKUP/LINKS ... and @n more kept as links, not named here', array('@n' => $more)), 'warning');
  }
  return $count;
}

/**
 * Whether a link leads, in the archive as on the site, to a place it holds.
 *
 * @param $roots
 *   The packed folders: start point of the walk => the folder.
 * @param $names
 *   The same start points => their names in the archive.
 * @param $start
 *   The start point the link was found under.
 * @param $path
 *   The link, relative to it.
 * @param $target
 *   What the link says.
 * @param $copy
 *   TRUE when the archive becomes a site of another name: a path that leaves
 *   the packed folder and comes back to it by name does not hold there.
 */
function _provision_backup_link_holds($roots, $names, $start, $path, $target, $copy = FALSE) {
  if ($path === '' || $target === '' || $target[0] === '/') {
    return FALSE;
  }
  $to = realpath(dirname($roots[$start] . '/' . $path) . '/' . $target);
  if ($to === FALSE) {
    return FALSE;
  }
  // Whether the path the link takes stays inside the archive.
  $depth = 0;
  $stays = TRUE;
  foreach (explode('/', dirname($names[$start] . '/' . $path) . '/' . $target) as $part) {
    if ($part === '..') {
      $depth--;
      if ($depth < 0) {
        $stays = FALSE;
        break;
      }
    }
    elseif ($part !== '' && $part !== '.') {
      $depth++;
    }
  }
  foreach ($roots as $key => $root) {
    if (($to === $root || strpos($to, $root . '/') === 0) && ($stays || ($key === $start && !$copy))) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * A file name as the task log can carry it: a control character, a byte that
 * is not UTF-8 and a character MySQL's three-byte utf8 cannot store each
 * become a question mark. One such byte would keep the whole line out.
 */
function _provision_backup_log_name($name) {
  if (preg_match('//u', $name)) {
    return preg_replace('/[\x00-\x1F\x7F-\x{9F}\x{10000}-\x{10FFFF}]/u', '?', $name);
  }
  return preg_replace('/[^\x20-\x7E]/', '?', $name);
}

/**
 * The folders a site's size is the sum of, escaped for the shell: the site
 * folder, and the stores its files and private links lead to when asked.
 */
function _provision_site_size_operands($site_path, $with_stores) {
  // '/.' measures the folder also where the site folder itself is a link.
  $folders = array(rtrim($site_path, '/') . '/.');
  if ($with_stores) {
    $folders = array_merge($folders, array_values(provision_site_own_stores($site_path)));
  }
  return implode(' ', array_map('drush_escapeshellarg', $folders));
}

/**
 * The total `du -s -c` printed last, or FALSE when it printed none.
 *
 * The total is the line whose label is no path. A run cut short by its
 * timeout has printed the folders it finished and no total: one of those is
 * never taken for the whole.
 */
function _provision_du_total($output) {
  $total = FALSE;
  if (is_array($output)) {
    foreach ($output as $line) {
      if (preg_match('/^(\d+)\s+[^\/]+$/', trim($line), $matches)) {
        $total = (float) $matches[1];
      }
    }
  }
  return $total;
}

/**
 * Measure a site directory in bytes, with its own files stores when asked.
 *
 * With $with_stores the figure is what an archive that carries the site's
 * files holds: the site folder and the account's own folders behind the files
 * and private links (provision_site_own_stores()), an attached mount
 * included. Without it, what an archive that keeps the links packs. No other
 * link is followed in either. Both come from one `du -s` (stat only, seconds
 * even for a store of a few hundred thousand files; a folder given twice is
 * counted once, as tar stores it once), bounded by a timeout so a
 * pathological tree cannot stall the task. Unreadable corners make du exit
 * non-zero while it still prints its total, so the total is taken whatever
 * the exit code.
 *
 * @return
 *   Bytes, or FALSE when the directory could not be measured: the caller then
 *   skips its check rather than refuse on a guess.
 */
function provision_site_bytes($site_path, $with_stores = TRUE) {
  if (empty($site_path) || !is_dir($site_path)) {
    return FALSE;
  }
  drush_shell_exec('timeout 900 du -s -c --block-size=1 -- ' . _provision_site_size_operands($site_path, $with_stores));
  return _provision_du_total(drush_shell_exec_output());
}

/**
 * Count the inodes of a site directory, with its own files stores when asked.
 *
 * Every file, directory and link takes an inode, so this is how many the
 * unpacked copy of the site needs. The same walk as provision_site_bytes
 * (one `du -s --inodes`, stat only, bounded by a timeout), and the total is
 * taken whatever du's exit code, for the same reason.
 *
 * @return
 *   The count, or FALSE when the directory could not be measured: the caller
 *   then skips its inode check rather than refuse on a guess.
 */
function provision_site_inodes($site_path, $with_stores = TRUE) {
  if (empty($site_path) || !is_dir($site_path)) {
    return FALSE;
  }
  drush_shell_exec('timeout 900 du -s -c --inodes -- ' . _provision_site_size_operands($site_path, $with_stores));
  return _provision_du_total(drush_shell_exec_output());
}

/**
 * The inodes of the filesystem holding a path: total, used and free.
 *
 * PHP has no call for it, so `df -P -i` is read; its POSIX format fixes the
 * column order (Inodes, IUsed, IFree) whatever the locale prints in the
 * header.
 *
 * @return
 *   array('total' => .., 'used' => .., 'free' => .., 'path' => the directory
 *   measured), or FALSE when it could not be read or the filesystem keeps no
 *   inode count (btrfs reports a total of 0): the caller then skips its
 *   inode check.
 */
function provision_path_inodes($path) {
  $probe = provision_path_probe($path);
  if ($probe === FALSE) {
    return FALSE;
  }
  drush_shell_exec('timeout 30 df -P -i -- %s', $probe);
  $output = drush_shell_exec_output();
  if (!is_array($output)) {
    return FALSE;
  }
  $found = FALSE;
  foreach ($output as $line) {
    $fields = preg_split('/\s+/', trim($line));
    if (count($fields) >= 6 && preg_match('/^\d+$/', $fields[1]) && preg_match('/^\d+$/', $fields[2]) && preg_match('/^\d+$/', $fields[3])) {
      $found = array(
        'total' => (float) $fields[1],
        'used' => (float) $fields[2],
        'free' => (float) $fields[3],
        'path' => $probe,
      );
    }
  }
  if ($found === FALSE || $found['total'] <= 0) {
    return FALSE;
  }
  return $found;
}

/**
 * The inodes a copying task must leave free on a filesystem: 50,000, or 2%
 * of its inodes when that is more -- the inode twin of
 * provision_space_margin(). A copy that lands the filesystem at zero free
 * inodes fails every write on it, every service's included.
 */
function provision_inode_margin($total) {
  $margin = 50000.0;
  if ($total * 0.02 > $margin) {
    $margin = $total * 0.02;
  }
  return $margin;
}

/**
 * Refuse a clone or migrate whose target cannot run on its command-line PHP.
 *
 * On a BOA account the shell wrapper picks the PHP of every Drush process
 * the backend starts, from the platform the process runs on: its line in
 * ~/static/control/cli-per-platform.info, else the account-wide phpNN.info
 * switch or cli.info. The target's deploy and verify are processes of their
 * own on the target alias, so they get the target platform's PHP, and the
 * wrapper refuses a core that cannot run on it before PHP starts -- but that
 * is after this task's safety copy. So ask the wrapper now: a no-op Drush
 * line on the target root and uri goes through /bin/sh the way the deploy
 * will, and a refusal comes back as its backend packet. On this line the
 * wrapper also judges the target's pages: a core that cannot run on the
 * PHP-FPM version the target would get (its multi-fpm.info line, else its
 * platform's in fpm-per-platform.info, else the account's default) is refused
 * the same way, where the page check would only move the site after a deploy
 * that answered HTTP 500.
 *
 * @param $task
 *   'clone' or 'migrate'.
 * @param $platform
 *   The target platform context name (NULL = the site's own).
 * @param $new_name
 *   The target site context name of a clone or a renaming migrate.
 *
 * @return
 *   TRUE when the target may run, or when no wrapper answers; FALSE, after
 *   drush_set_error(), when the wrapper refuses it.
 */
function provision_cli_php_target_preflight($task, $platform = NULL, $new_name = NULL) {
  if (@realpath('/bin/sh') !== '/opt/local/bin/websh' || !defined('DRUSH_COMMAND')) {
    return TRUE;
  }
  $root = d()->platform->root;
  if (!empty($platform)) {
    $target_platform = d($platform);
    if (is_object($target_platform) && !empty($target_platform->root)) {
      $root = $target_platform->root;
    }
  }
  $uri = d()->uri;
  if (!empty($new_name)) {
    $uri = ltrim($new_name, '@');
  }
  if (empty($root) || empty($uri)) {
    return TRUE;
  }
  // The docroot the deploy will use: a platform registered at its composer
  // root gets its web/docroot/html below it (the site context does the same).
  $root = provision_auto_fix_platform_root($root);
  // stderr goes nowhere: in backend mode Drush writes every log entry there as
  // a packet, and this process's stderr is the pipe its own task reads. The
  // wrapper's answer comes back on stdout. --boa-cli-php-probe makes the
  // wrapper judge the line as the site task it stands for (version alone
  // loads no codebase and would pass); --strict=0 lets Drush ignore it.
  $cmd = 'php ' . escapeshellarg(DRUSH_COMMAND) . ' --root=' . escapeshellarg($root)
    . ' --uri=' . escapeshellarg($uri) . ' --strict=0 --boa-cli-php-probe --backend=2 version 2>/dev/null';
  $output = array();
  $rc = 0;
  exec($cmd, $output, $rc);
  $text = implode("\n", $output);
  if (!preg_match('/DRUSH_BACKEND_OUTPUT_START>>>(.*)<<<DRUSH_BACKEND_OUTPUT_END/s', $text, $m)) {
    return TRUE;
  }
  $data = json_decode($m[1], TRUE);
  if (!is_array($data) || empty($data['error_log']['BOA_CLI_PHP_REFUSED'])) {
    return TRUE;
  }
  $msg = implode(' ', (array) $data['error_log']['BOA_CLI_PHP_REFUSED']);
  return drush_set_error('PROVISION_CLI_PHP_TARGET', dt('@what refused before the safety copy, for the target: @msg', array('@what' => ucfirst($task) . ' of ' . d()->uri, '@msg' => $msg)));
}

/**
 * Refuse a copying task before it starts when its copies cannot fit.
 *
 * A clone, a migrate and a restore each make a safety copy of the site and
 * unpack another copy, and a site whose files live in the per-account store
 * is copied in full: a 74 GB site cloned onto a disk with less room than
 * that filled it 44 minutes into the task, took nginx and mysqld down with
 * ENOSPC for the whole box, and rolled back. Measured before a byte is
 * written, refused with the numbers when it cannot fit. Estimates: the
 * safety copy is counted at the site's full size (compression only helps),
 * the unpacked copy at the same, and a renamed site's store copy at the
 * store's size; a very compressible site may be refused with a little room
 * to spare, which is the cheap side of that error.
 *
 * The Backdrop, Grav and Textpattern upgrades that deploy into another
 * platform make the same copies as a clone ('upgrade'). An upgrade in
 * place, a rename and a Backup task of its own add only the safety copy, an
 * archive in the backups directory ('inplace-upgrade', 'rename', 'backup'),
 * sized by what the backup mode puts in it.
 *
 * @param $task
 *   'clone', 'migrate', 'restore', 'upgrade', 'inplace-upgrade', 'rename'
 *   or 'backup', the flow whose copies are counted.
 * @param $platform
 *   The target platform context name for a clone or migrate (NULL = same).
 * @param $new_name
 *   The target site context name of a clone or a migrate under a new name.
 * @param $restore_file
 *   The archive a restore unpacks.
 *
 * @return
 *   TRUE when the copies fit or the question could not be judged; FALSE,
 *   after drush_set_error(), when they cannot.
 */
function provision_copy_task_space_preflight($task, $platform = NULL, $new_name = NULL, $restore_file = NULL) {
  // The operator's valve for an estimate that gets a box wrong.
  if (is_file('/data/conf/disable_space_preflight.cnf')) {
    return TRUE;
  }
  if (function_exists('provision_is_hostmaster_site') && provision_is_hostmaster_site()) {
    return TRUE;
  }
  $site_path = d()->site_path;
  $backup_path = d('@server_master')->backup_path;
  $aegir_root = d('@server_master')->aegir_root;
  $store_root = $aegir_root . '/static/files';
  $source_root = d()->platform->root;
  $target_root = $source_root;
  if (!empty($platform)) {
    $target_platform = d($platform);
    if (is_object($target_platform) && !empty($target_platform->root)) {
      $target_root = $target_platform->root;
    }
  }
  $labels = array('inplace-upgrade' => 'Upgrade');
  $what = (isset($labels[$task]) ? $labels[$task] : ucfirst($task)) . ' of ' . d()->uri;
  $gb = 1073741824;
  $full_bytes = provision_site_bytes($site_path, TRUE);
  if ($full_bytes === FALSE) {
    // Fail open, loudly: a refusal on a guess would be the worse error, and
    // the extraction's own floor still stands.
    drush_log(dt('SPACE/PREFLIGHT @what: @path could not be measured within the bound, so the space check is SKIPPED; make sure the copies fit (about twice the site\'s size with its files)', array('@what' => $what, '@path' => $site_path)), 'warning');
    return TRUE;
  }
  // The volatile cache directories are tagged out of every archive and so
  // never unpacked either; for a site with gigabytes of image styles they
  // are the difference between a fit and a false refusal.
  $excluded_bytes = provision_site_excluded_bytes($site_path);
  if ($excluded_bytes > 0 && $excluded_bytes < $full_bytes) {
    $full_bytes -= $excluded_bytes;
  }
  else {
    $excluded_bytes = 0;
  }
  $excluded_inodes = 0;
  // Every file of the unpacked copy takes an inode, and a filesystem runs
  // out of them while df -h still shows free space: the copy is counted in
  // files as well, on the same terms (its own stores counted, cache
  // directories left out). Unmeasured, the inode side is skipped, never refused. An
  // archive is one file, so the tasks that add only their safety copy skip
  // the count.
  $archive_only = in_array($task, array('backup', 'rename', 'inplace-upgrade'), TRUE);
  $full_inodes = $archive_only ? 0 : provision_site_inodes($site_path, TRUE);
  if ($full_inodes === FALSE) {
    drush_log(dt('SPACE/PREFLIGHT @what: the files of @path could not be counted within the bound, so the inode check is SKIPPED', array('@what' => $what, '@path' => $site_path)), 'warning');
  }
  elseif (!$archive_only) {
    $excluded_inodes = provision_site_excluded_inodes($site_path);
    if ($excluded_inodes > 0 && $excluded_inodes < $full_inodes) {
      $full_inodes -= $excluded_inodes;
    }
    else {
      $excluded_inodes = 0;
    }
  }
  $copy_inodes = ($full_inodes === FALSE) ? 0 : $full_inodes;
  // The database dump a restorable safety copy writes: uncompressed into the
  // site directory first, then inside the archive, then unpacked again. For
  // a database-heavy site it is the largest single new file of the task.
  // The tasks that add only their safety copy ask the database only when
  // that copy dumps it (below): a files-only Backup must not need the server
  $db_bytes = $archive_only ? 0 : provision_site_database_bytes();
  $needs = array();
  $detail = array();
  $basis = dt('every copy is counted at the site\'s full size with its own files and private folders, or at the archive\'s size when that is larger');
  $unpack_bytes = 0;
  $unpack_inodes = 0;
  switch ($task) {
    case 'clone':
    case 'upgrade':
      // The safety copy is forced restorable (self-contained, its stores packed)
      // and the deploy unpacks all of it beside the source; when the store
      // sits on another filesystem than the platform, the unshare that moves
      // the unpacked files into the store is a copy there as well.
      $needs[] = array($backup_path, $full_bytes + $db_bytes, 0);
      $needs[] = array($target_root, $full_bytes + $db_bytes, $copy_inodes);
      $needs[] = array($source_root, $db_bytes, 0);
      $unpack_bytes = $full_bytes + $db_bytes;
      $unpack_inodes = $copy_inodes;
      $copy = ($task == 'clone') ? 'clone' : 'upgraded copy';
      $detail[] = dt('a self-contained safety copy (@gb GB) and the unpacked @copy (@gb GB)', array('@gb' => round(($full_bytes + $db_bytes) / $gb, 1), '@copy' => $copy));
      if (provision_path_device($store_root) !== provision_path_device($target_root)) {
        $needs[] = array($store_root, $full_bytes, $copy_inodes);
        $detail[] = dt('the @copy\'s own store on its separate filesystem (@gb GB)', array('@gb' => round($full_bytes / $gb, 1), '@copy' => $copy));
      }
      break;

    case 'restore':
      // Its safety copy is forced restorable too; the archive it unpacks
      // holds a site about the size of the live one, and never less than
      // the archive itself.
      $archive_bytes = (!empty($restore_file) && is_file($restore_file)) ? (float) filesize($restore_file) : 0;
      $unpack_bytes = max($archive_bytes, $full_bytes + $db_bytes);
      $unpack_inodes = $copy_inodes;
      $needs[] = array($backup_path, $full_bytes + $db_bytes, 0);
      $needs[] = array($target_root, $unpack_bytes, $unpack_inodes);
      $needs[] = array($source_root, $db_bytes, 0);
      $detail[] = dt('a self-contained safety copy (@gb GB) and the unpacked archive (about @ugb GB, a lower bound)', array('@gb' => round(($full_bytes + $db_bytes) / $gb, 1), '@ugb' => round($unpack_bytes / $gb, 1)));
      break;

    case 'backup':
    case 'rename':
    case 'inplace-upgrade':
      // Only the safety copy is new: the site's own files stay where they
      // are. The archive carries what the backup mode asks for: the dump
      // alone, the files without it, or the files with it, its own stores
      // packed when provision_backup_packs_stores() says so. A Backup
      // task's mode is the one its validate hook latched.
      if ($task == 'backup' && function_exists('provision_backup_mode_resolve')) {
        $mode = provision_backup_mode_resolve();
      }
      else {
        $mode = function_exists('provision_backup_mode_sanitize') ? provision_backup_mode_sanitize(drush_get_option('selected_backup_mode', FALSE)) : FALSE;
        // A rename's or an upgrade's pre-hook forces its safety copy to the
        // restorable mode after this check runs (Grav, TXP): size that one
        if (empty($mode)) {
          $mode = 'site_files_with_mysqldump';
        }
      }
      $archive_bytes = 0;
      if ($mode != 'backup_mysqldump_only') {
        $dereference = provision_backup_packs_stores($mode);
        // A TXP archive never follows links, in any mode (txp/backup.provision.inc)
        if (function_exists('provision_platform_is_txp') && provision_platform_is_txp(d())) {
          $dereference = FALSE;
        }
        $archive_bytes = $full_bytes;
        if (!$dereference) {
          $local_bytes = provision_site_bytes($site_path, FALSE);
          if ($local_bytes !== FALSE) {
            $archive_bytes = $local_bytes;
          }
        }
      }
      $dump_bytes = ($mode == 'site_files_without_db_backup') ? 0 : provision_site_database_bytes();
      $needs[] = array($backup_path, $archive_bytes + $dump_bytes, 0);
      $detail[] = dt('a safety copy of about @gb GB', array('@gb' => round(($archive_bytes + $dump_bytes) / $gb, 1)));
      // A copy with a mode, as every one sized here has, writes the dump
      // uncompressed into the site directory first and then packs it.
      if (!empty($mode) && $dump_bytes > 0) {
        $needs[] = array($site_path, $dump_bytes, 0);
        $detail[] = dt('the database dump written into the site directory first (@dgb GB)', array('@dgb' => round($dump_bytes / $gb, 1)));
      }
      $basis = dt('the safety copy is counted at what its backup mode packs: the database alone, or the site folder, its own files and private folders with it only when the mode or /data/conf/dereference_backups.conf says so, and its database when the mode carries one');
      break;

    case 'migrate':
      // The safety copy keeps links unless a files-carrying mode was asked
      // for or the operator opted into dereferencing. With links kept, a
      // site renamed under a new name gets its own copy of the whole store
      // (the unshare copies it, cache directories included) and a same-name
      // migrate keeps it. With the store's files in the copy, the deploy
      // unpacks them as plain directories and the conversion moves them into
      // the store: a rename on one filesystem, a copy onto a store on another.
      $local_bytes = provision_site_bytes($site_path, FALSE);
      if ($local_bytes === FALSE) {
        $local_bytes = $full_bytes;
      }
      $asked_mode = function_exists('provision_backup_mode_sanitize') ? provision_backup_mode_sanitize(drush_get_option('selected_backup_mode', FALSE)) : FALSE;
      $dereference = provision_backup_packs_stores($asked_mode);
      $archive_bytes = $dereference ? $full_bytes : $local_bytes;
      $unpack_bytes = $archive_bytes;
      $renamed = !empty($new_name) && ltrim($new_name, '@') != ltrim(d()->name, '@');
      $linked = is_link($site_path . '/files') || is_link($site_path . '/private');
      $store_apart = provision_path_device($store_root) !== provision_path_device($target_root);
      $store_copy = $linked && ($dereference ? $store_apart : $renamed);
      $local_inodes = $copy_inodes;
      if ($full_inodes !== FALSE && (!$dereference || $store_copy)) {
        $local_inodes = provision_site_inodes($site_path, FALSE);
        if ($local_inodes === FALSE) {
          $local_inodes = $copy_inodes;
        }
      }
      $unpack_inodes = $dereference ? $copy_inodes : $local_inodes;
      // The fast path dumps the database uncompressed into the backups
      // directory's transient store, once.
      $needs[] = array($backup_path, $archive_bytes + $db_bytes, 0);
      $needs[] = array($target_root, $archive_bytes, $unpack_inodes);
      $detail[] = dt('a safety copy (@gb GB, plus a @dgb GB database dump) and the unpacked site (@gb GB)', array('@gb' => round($archive_bytes / $gb, 1), '@dgb' => round($db_bytes / $gb, 1)));
      $basis = dt('every copy is counted at the site\'s size, its own files and private folders only where the safety copy carries them');
      if ($store_copy) {
        if ($dereference) {
          // the unpacked directories, which the archive left the cache
          // directories out of
          $store_bytes = $full_bytes - $local_bytes;
          $store_inodes = max(0, $copy_inodes - $local_inodes);
          $store_what = dt('the move of the store\'s files onto its separate filesystem (@gb GB)', array('@gb' => round($store_bytes / $gb, 1)));
        }
        else {
          // the whole store, its cache directories included
          $store_bytes = $full_bytes + $excluded_bytes - $local_bytes;
          $store_inodes = max(0, $copy_inodes + $excluded_inodes - $local_inodes);
          $store_what = dt('the renamed site\'s own copy of the store (@gb GB)', array('@gb' => round($store_bytes / $gb, 1)));
        }
        if ($store_bytes > 0) {
          $needs[] = array($store_root, $store_bytes, $store_inodes);
          $detail[] = $store_what;
        }
      }
      break;

    default:
      return TRUE;
  }
  // Sum per filesystem: two copies on one device need room for both.
  $by_device = array();
  foreach ($needs as $need) {
    list($path, $bytes, $inodes) = $need;
    if (($bytes <= 0 && $inodes <= 0) || empty($path)) {
      continue;
    }
    $probe = provision_path_probe($path);
    $device = provision_path_device($path);
    if ($probe === FALSE || $device === FALSE) {
      drush_log(dt('SPACE/PREFLIGHT @what: @path could not be examined, @gb GB of the estimate went unchecked', array('@what' => $what, '@path' => $path, '@gb' => round($bytes / $gb, 1))), 'warning');
      continue;
    }
    if (!isset($by_device[$device])) {
      $by_device[$device] = array('path' => $probe, 'need' => 0, 'inodes' => 0);
    }
    $by_device[$device]['need'] += $bytes;
    $by_device[$device]['inodes'] += $inodes;
  }
  drush_log(dt('SPACE/PREFLIGHT @what: the site measures @gb GB@files with its own files and private folders (cache directories left out); the task needs @detail', array(
    '@what' => $what,
    '@gb' => round($full_bytes / $gb, 1),
    '@files' => ($full_inodes === FALSE || $archive_only) ? '' : dt(' in @n files', array('@n' => number_format($full_inodes, 0, '.', ','))),
    '@detail' => implode(dt(' and '), $detail),
  )), 'info');
  foreach ($by_device as $device) {
    $free = @disk_free_space($device['path']);
    if ($free === FALSE) {
      drush_log(dt('SPACE/PREFLIGHT @what: the free space at @path could not be read, that filesystem went unchecked', array('@what' => $what, '@path' => $device['path'])), 'warning');
      continue;
    }
    $margin = provision_space_margin($device['path']);
    if ($free < $device['need'] + $margin) {
      drush_set_error('PROVISION_INSUFFICIENT_SPACE', dt('@what needs about @need @unit free on the filesystem holding @path (@margin @unit of it headroom) but only @free @unit is free: free space first, nothing was written (@basis; /data/conf/disable_space_preflight.cnf turns this check off)', array(
        '@what' => $what,
        '@basis' => $basis,
        '@path' => $device['path'],
      ) + provision_space_figures($device['need'] + $margin, $margin, $free)));
      return FALSE;
    }
  }
  foreach ($by_device as $device) {
    if ($device['inodes'] <= 0) {
      continue;
    }
    $in = provision_path_inodes($device['path']);
    if ($in === FALSE) {
      continue;
    }
    $imargin = provision_inode_margin($in['total']);
    if ($in['free'] < $device['inodes'] + $imargin) {
      drush_set_error('PROVISION_INSUFFICIENT_INODES', dt('@what needs about @need free inodes on the filesystem holding @path (@margin of them headroom) but only @free are free: every file takes an inode, so a filesystem runs out of them while df -h still shows free space (df -i shows them); free inodes first, nothing was written (the copy is counted with the site\'s own files and private folders; /data/conf/disable_space_preflight.cnf turns this check off)', array(
        '@what' => $what,
        '@need' => number_format($device['inodes'] + $imargin, 0, '.', ','),
        '@margin' => number_format($imargin, 0, '.', ','),
        '@path' => $device['path'],
        '@free' => number_format($in['free'], 0, '.', ','),
      )));
      return FALSE;
    }
  }
  // For the re-check at the deploy seam, once the safety copy exists.
  drush_set_option('space_preflight_unpack_bytes', $unpack_bytes);
  drush_set_option('space_preflight_unpack_inodes', $unpack_inodes);
  drush_set_option('space_preflight_unpack_path', $target_root);
  return TRUE;
}

/**
 * The bytes of a site's tagged-out cache directories, in its stores as well.
 *
 * PROVISION_BACKUP_EXCLUDED_DIRECTORIES (the Drupal/Backdrop set) is what the
 * archive's --exclude-tag skips; a lineage without the constant measures 0.
 */
function provision_site_excluded_bytes($site_path) {
  // The set is defined with the backup command, which a copying task's
  // validate hook runs before: load it (include_once, as Drush does).
  if (!defined('PROVISION_BACKUP_EXCLUDED_DIRECTORIES') && function_exists('drush_command_include')) {
    drush_command_include('provision-backup');
  }
  if (!defined('PROVISION_BACKUP_EXCLUDED_DIRECTORIES') || empty($site_path)) {
    return 0;
  }
  $dirs = provision_backup_walked_dirs($site_path, PROVISION_BACKUP_EXCLUDED_DIRECTORIES, provision_site_own_stores($site_path));
  if (empty($dirs)) {
    return 0;
  }
  drush_shell_exec('timeout 300 du -s --block-size=1 -- ' . implode(' ', array_map('drush_escapeshellarg', $dirs)));
  $output = drush_shell_exec_output();
  $bytes = 0;
  if (is_array($output)) {
    foreach ($output as $line) {
      if (preg_match('/^(\d+)\s/', trim($line), $matches)) {
        $bytes += (float) $matches[1];
      }
    }
  }
  return $bytes;
}

/**
 * The inodes of a site's tagged-out cache directories, in its stores as well:
 * the files of the same set provision_site_excluded_bytes() measures, which the
 * archive skips and so no copy unpacks.
 */
function provision_site_excluded_inodes($site_path) {
  // The set is defined with the backup command, which a copying task's
  // validate hook runs before: load it (include_once, as Drush does).
  if (!defined('PROVISION_BACKUP_EXCLUDED_DIRECTORIES') && function_exists('drush_command_include')) {
    drush_command_include('provision-backup');
  }
  if (!defined('PROVISION_BACKUP_EXCLUDED_DIRECTORIES') || empty($site_path)) {
    return 0;
  }
  $dirs = provision_backup_walked_dirs($site_path, PROVISION_BACKUP_EXCLUDED_DIRECTORIES, provision_site_own_stores($site_path));
  if (empty($dirs)) {
    return 0;
  }
  drush_shell_exec('timeout 300 du -s --inodes -- ' . implode(' ', array_map('drush_escapeshellarg', $dirs)));
  $output = drush_shell_exec_output();
  $inodes = 0;
  if (is_array($output)) {
    foreach ($output as $line) {
      if (preg_match('/^(\d+)\s/', trim($line), $matches)) {
        $inodes += (float) $matches[1];
      }
    }
  }
  return $inodes;
}

/**
 * The nearest existing directory at or above a path, FALSE when none.
 */
function provision_path_probe($path) {
  $probe = (string) $path;
  while ($probe !== '' && $probe !== '/' && $probe !== '.' && !is_dir($probe)) {
    $probe = dirname($probe);
  }
  return is_dir($probe) ? $probe : FALSE;
}

/**
 * The device a path lives on (as a string key), FALSE when unknown.
 */
function provision_path_device($path) {
  $probe = provision_path_probe($path);
  if ($probe === FALSE) {
    return FALSE;
  }
  $stat = @stat($probe);
  return ($stat === FALSE) ? FALSE : (string) $stat['dev'];
}

/**
 * The figures of a space message in a unit that tells the need from the free.
 *
 * A tenth of a gigabyte hides a shortfall of a few megabytes: a filesystem
 * 4 MB short of a copy's room read "needs about 3 GB free ... but only 3 GB
 * is free". The figures stay in gigabytes, rounded to a tenth, while the need
 * and the free space differ there; otherwise they are given in the first of
 * MB, KB and bytes that tells the two apart, the headroom in the same unit.
 *
 * @return array
 *   '@need', '@margin' and '@free', and their '@unit'.
 */
function provision_space_figures($need, $margin, $free) {
  $units = array(
    array(1073741824, 1, 'GB'),
    array(1048576, 0, 'MB'),
    array(1024, 0, 'KB'),
    array(1, 0, 'bytes'),
  );
  foreach ($units as $unit) {
    $n = round($need / $unit[0], $unit[1]);
    $f = round($free / $unit[0], $unit[1]);
    if ($n != $f || $unit[0] == 1) {
      return array(
        '@need' => $n,
        '@margin' => round($margin / $unit[0], $unit[1]),
        '@free' => $f,
        '@unit' => $unit[2],
      );
    }
  }
}

/**
 * The headroom a copying task must leave on a filesystem: 2 GB, or 2% of
 * the filesystem when that is more. A copy that lands the box at zero is
 * the failure this exists to prevent, and BOA's own scripts stop at 90%.
 */
function provision_space_margin($path) {
  $margin = 2.0 * 1073741824;
  $total = @disk_total_space($path);
  if ($total !== FALSE && $total * 0.02 > $margin) {
    $margin = $total * 0.02;
  }
  return $margin;
}

/**
 * Re-check the unpacked copy's room at the deploy seam.
 *
 * The pre-flight ran before the safety copy, which takes as long as gzipping
 * the site takes -- 43 minutes for the incident's 74 GB -- and the room can
 * go elsewhere meanwhile. The archive exists now, so the question is only
 * whether the unpacked copy still fits with the same headroom; a refusal
 * here rolls the task back like any other failure before the deploy, the
 * archive included.
 */
function provision_copy_task_space_recheck($what) {
  if (is_file('/data/conf/disable_space_preflight.cnf')) {
    return TRUE;
  }
  $bytes = (float) drush_get_option('space_preflight_unpack_bytes', 0);
  $path = drush_get_option('space_preflight_unpack_path', '');
  if ($bytes <= 0 || empty($path)) {
    return TRUE;
  }
  $probe = provision_path_probe($path);
  if ($probe === FALSE) {
    return TRUE;
  }
  $free = @disk_free_space($probe);
  if ($free === FALSE) {
    return TRUE;
  }
  $margin = provision_space_margin($probe);
  if ($free < $bytes + $margin) {
    drush_set_error('PROVISION_INSUFFICIENT_SPACE', dt('@what: the safety copy is done, but only @free @unit is free on the filesystem holding @path for the @need @unit unpacked copy (@margin @unit of it headroom); the room went elsewhere since the pre-flight, free space and retry', array(
      '@what' => $what,
      '@path' => $probe,
    ) + provision_space_figures($bytes + $margin, $margin, $free)));
    return FALSE;
  }
  // The same for the inodes the unpacked copy's files take
  $inodes = (float) drush_get_option('space_preflight_unpack_inodes', 0);
  if ($inodes > 0) {
    $in = provision_path_inodes($probe);
    if ($in !== FALSE) {
      $imargin = provision_inode_margin($in['total']);
      if ($in['free'] < $inodes + $imargin) {
        drush_set_error('PROVISION_INSUFFICIENT_INODES', dt('@what: the safety copy is done, but only @free inodes are free on the filesystem holding @path for the @need the unpacked copy\'s files take (@margin of them headroom); they went elsewhere since the pre-flight, free inodes (df -i) and retry', array(
          '@what' => $what,
          '@free' => number_format($in['free'], 0, '.', ','),
          '@path' => $probe,
          '@need' => number_format($inodes + $imargin, 0, '.', ','),
          '@margin' => number_format($imargin, 0, '.', ','),
        )));
        return FALSE;
      }
    }
  }
  return TRUE;
}

/**
 * The site's database on disk, in bytes, as the safety copy's dump will
 * roughly weigh: the data and index lengths of its tables, read through the
 * database server's own connection. Zero when the site carries no database
 * name (a Grav capsule) or the server gives no figure: the estimate then
 * simply lacks the dump term. A server that cannot be reached sets the
 * connection error, as the dump itself would, so call it only for a copy
 * that dumps the database.
 */
function provision_site_database_bytes() {
  // The site's credentials: its own drushrc.php, read (never included) as
  // the Backdrop and Grav layers read it, else Drush's 'site' context, which
  // holds that file once a task bootstrapped the site (before that it can
  // be the platform's sites/default); never a property of the context object
  $db_name = '';
  if (d()->type === 'site' && !empty(d()->site_path)) {
    $drushrc = d()->site_path . '/drushrc.php';
    $body = is_readable($drushrc) ? @file_get_contents($drushrc) : FALSE;
    if (is_string($body) && preg_match('/\$options\s*\[\s*[\'"]db_name[\'"]\s*\]\s*=\s*[\'"]([A-Za-z0-9_]+)[\'"]/', $body, $m)) {
      $db_name = $m[1];
    }
  }
  if ($db_name === '') {
    $db_name = (string) drush_get_option('db_name', '', 'site');
  }
  if ($db_name === '' || !preg_match('/^[A-Za-z0-9_]+$/', $db_name)) {
    return 0;
  }
  try {
    $db = d()->service('db');
    if (!is_object($db) || !method_exists($db, 'query') || $db instanceof Provision_Service_null) {
      return 0;
    }
    $result = $db->query("SELECT COALESCE(SUM(data_length + index_length), 0) FROM information_schema.tables WHERE table_schema = '%s'", $db_name);
    if (!is_object($result) || !method_exists($result, 'fetch')) {
      return 0;
    }
    $row = $result->fetch(PDO::FETCH_NUM);
    return (is_array($row) && isset($row[0])) ? (float) $row[0] : 0;
  }
  catch (Exception $e) {
    return 0;
  }
}

/**
 * The CA file a database link to $host is checked against, or FALSE.
 *
 * An account in remote database mode whose _THIS_DB_TLS=YES has passed a
 * checked connection to its server gets two files from BOA, both readable by
 * the account's backend and its sites: /data/conf/<account>_db_tls_host.txt,
 * the server's name as the account reaches it, and
 * /data/conf/<account>_db_tls_ca.pem, the CA its certificate is checked
 * against. The account is the user this process runs as. A link to any other
 * host, localhost included, and every link of an account without both files,
 * is left as it was. PHP 5.6-safe.
 */
function provision_db_tls_ca($host) {
  static $tls = NULL;
  if ($tls === NULL) {
    $tls = array('host' => '', 'ca' => '');
    $user = '';
    if (function_exists('posix_geteuid') && function_exists('posix_getpwuid')) {
      $pw = posix_getpwuid(posix_geteuid());
      if (is_array($pw) && isset($pw['name'])) {
        $user = (string) $pw['name'];
      }
    }
    if ($user !== '' && preg_match('/^[a-z0-9._-]+$/', $user)) {
      $host_file = '/data/conf/' . $user . '_db_tls_host.txt';
      $ca_file = '/data/conf/' . $user . '_db_tls_ca.pem';
      if (@is_file($host_file) && @is_file($ca_file) && @is_readable($ca_file)) {
        $tls['host'] = trim((string) @file_get_contents($host_file));
        $tls['ca'] = $ca_file;
      }
    }
  }
  if ($tls['host'] === '' || (string) $host !== $tls['host']) {
    return FALSE;
  }
  return $tls['ca'];
}

/**
 * The PDO attribute that gives the MySQL driver its CA file, or FALSE.
 *
 * PHP 8.4 adds Pdo\Mysql::ATTR_SSL_CA and 8.5 deprecates the older
 * PDO::MYSQL_ATTR_SSL_CA, so the newer name is read first. PHP 5.6-safe.
 */
function provision_db_tls_pdo_key() {
  if (defined('Pdo\Mysql::ATTR_SSL_CA')) {
    return constant('Pdo\Mysql::ATTR_SSL_CA');
  }
  if (defined('PDO::MYSQL_ATTR_SSL_CA')) {
    return constant('PDO::MYSQL_ATTR_SSL_CA');
  }
  return FALSE;
}

/**
 * Whether this PHP can open TLS to a server that allows TLS 1.2 or later.
 *
 * PHP 5.6, 7.0 and 7.1 give mysqlnd a stream that offers TLS 1.0 alone, so a
 * link given a CA there fails to connect: below 7.2 the link is left as it
 * was. PHP 5.6-safe.
 */
function provision_db_tls_php_ok() {
  return PHP_VERSION_ID >= 70200 && provision_db_tls_pdo_key() !== FALSE;
}

/**
 * Write a site's settings file again at its Enable when it names another CA.
 *
 * The CA of a checked database link (provision_db_tls_ca()) reaches
 * settings.php at a Verify, and a disabled site takes none: one disabled
 * while its account armed or dropped that link kept the file it had, and an
 * Enable writes no settings file. The file is written again only when the CA
 * it names is not the one its link now gets, and only with the site's
 * database settings loaded; otherwise it is left as it is. PHP 5.6-safe.
 *
 * @param string $writer
 *   The settings writer of the site's CMS.
 */
function provision_db_tls_settings_follow($writer) {
  if (d()->type !== 'site' || !function_exists($writer)) {
    return;
  }
  $text = @file_get_contents(d()->site_path . '/settings.php');
  if (!is_string($text) || $text === '') {
    return;
  }
  $named = '';
  if (preg_match('#/data/conf/[a-z0-9._-]+_db_tls_ca\.pem#', $text, $m)) {
    $named = $m[0];
  }
  $host = urldecode((string) drush_get_option('db_host', '', 'site'));
  if ((string) provision_db_tls_ca($host) === $named) {
    return;
  }
  if ($host === '' || !drush_get_option('db_name', '', 'site')
    || !drush_get_option('db_passwd', '', 'site')) {
    drush_log(dt('The settings file of @site does not name the CA its database link now gets, and its database settings are not loaded: Verify the site.', array('@site' => d()->uri)), 'warning');
    return;
  }
  call_user_func($writer);
  provision_drupal_push_site();
  drush_log(dt('Wrote the settings file of @site again: the CA its database link is checked against changed while it was disabled.', array('@site' => d()->uri)), 'ok');
}
