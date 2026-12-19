<?php
/**
 * @file
 * Textpattern (TXP) specific functions for the provisioning framework.
 *
 * Parallel of backdrop/provision_backdrop.drush.inc for Textpattern platforms
 * and sites. Every command hook in this layer early-returns unless the context
 * root is a TXP root (provision_platform_is_txp(), defined once in the
 * always-loaded provision.inc); the Drupal-layer hooks carry a single added
 * early-return on the provision_platform_is_foreign_cms() union, so both
 * commandfiles fire for every command and the guards make them mutually
 * exclusive.
 *
 * TXP has no Drupal lineage at all: no version integer for the Drupal layer's
 * gates (the whole reason this layer exists), no drush bootstrap class (nothing
 * here ever bootstraps the CMS through drush -- engines act on files and the
 * DB directly, and the install/upgrade shims run Textpattern's own libs in a
 * separate modern-PHP process), and no CMS cron (core needs none).
 *
 * PHP floor: TXP support requires PHP >= 8.4 at task runtime (enforced in the
 * task validate hooks). THIS file and the per-command hook include files stay
 * syntax-conservative because drush includes them at commandfile discovery on
 * every box the shared provision tree ships to; the engines under txp/txp/ and
 * the classes/templates load only on guarded TXP paths.
 */

// The admin side of every TXP multisite site is path-mapped on the site vhost
// (no admin subdomain): https://<uri>/<this path>/ -> sites/<uri>/admin/.
// Single URL segment only; the on-disk directory is always 'admin'.
if (!defined('PROVISION_TXP_ADMIN_PATH')) {
  define('PROVISION_TXP_ADMIN_PATH', 'txpadmin');
}

// Templates render via eval() (Provision_Config::render_template), where
// __FILE__ no longer points at the template dir -- this constant, set at real
// include time, is how the templates find this layer on disk.
if (!defined('PROVISION_TXP_DIR')) {
  define('PROVISION_TXP_DIR', dirname(__FILE__));
}

/**
 * Implements hook_drush_init().
 */
function provision_txp_drush_init() {
  provision_txp_provision_register_autoload();
}

/**
 * Implements hook_drush_command().
 *
 * The TXP lifecycle verbs that have no shared analogue: the release upgrade
 * (a move onto a newer-core platform plus Textpattern's own update chain, run
 * on the COPY), the same-platform rename, and the deliberate same-URI cutover
 * that chains the two. Registered HERE (the owned TXP layer), not in
 * provision.drush.inc, so the whole feature stays additive.
 *
 * Hook functions live in the reversed-dotted command includes Drush resolves
 * beside this file (provision-txp-upgrade => upgrade.txp.provision.inc); Drush
 * COLLAPSES the commandfile prefix out of the validate/command/rollback hook
 * names because the command name starts with it, while the pre/post variations
 * keep the doubled form (includes/command.inc:405 in the Drush 8 fork).
 */
function provision_txp_drush_command() {
  $items = array();
  $items['provision-txp-upgrade'] = array(
    'description' => 'Upgrade a Textpattern site to a newer core release as a NEW site on a newer Textpattern platform (copy-preserving: the source keeps serving untouched; the copy runs the CMS update chain).',
    'arguments' => array(
      '@new_site' => dt('The Drush alias of the new site (a new, unused uri).'),
      '@platform_name' => dt('The Drush alias of the target Textpattern platform; its core must be NEWER than the source site\'s database version.'),
    ),
    'options' => array(
      'new_db_server' => dt('Optional db server alias for the copy.'),
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @txpsite provision-txp-upgrade @newsite @platform_txp' => 'Copy the site onto the newer Textpattern platform under the new uri and run the update chain on the copy.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
  );
  $items['provision-txp-rename'] = array(
    'description' => 'Rename a Textpattern site in place on its own platform: move the site directory, re-point every uri-bound surface and serve the new name. Identity (blog_uid, images, content) is preserved.',
    'arguments' => array(
      'new_name' => dt('The new uri for this site (a free name on the same platform).'),
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @txpsite provision-txp-rename new.example' => 'Serve this site at the new uri and retire the old one.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
  );
  $items['provision-txp-cutover'] = array(
    'description' => 'Make this Textpattern site answer at a domain currently held by another site (typically its upgrade source): retire that site (backup first), then rename this site to the freed domain.',
    'arguments' => array(
      'target_domain' => dt('The domain to take over (usually the upgrade source\'s original domain).'),
    ),
    'options' => array(
      'cutover_source' => dt('Context name of the site currently holding the domain (resolved by the frontend at execution time; omitted when the domain is free).'),
      'cutover_platform_nid' => dt('Frontend node id of this site\'s platform (accepted for frontend parity; the rename leg moves no platform).'),
      'cutover_db_server_nid' => dt('Frontend node id of this site\'s db server (accepted for frontend parity; the rename leg moves no database).'),
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @new.example provision-txp-cutover example.tld' => 'Retire the site at example.tld (backed up first) and rename this site to it.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
  );
  return $items;
}

/**
 * Implements hook_bootstrap_candidates().
 *
 * The BackdropBoot pattern: the boot class ships HERE (zero drush-fork
 * changes) and only satisfies the bootstrap-phase gate for provision task
 * commands on TXP roots -- no CMS code ever runs under drush.
 */
function provision_txp_bootstrap_candidates() {
  // The hook contract takes CLASS NAMES; drush instantiates and caches them
  // itself (an instance here fatals in drush_get_bootstrap_candidates()).
  require_once dirname(__FILE__) . '/Provision/TxpBoot.php';
  return array('Provision_TxpBoot');
}

/**
 * Register our directory as a place to find provision classes.
 */
function provision_txp_provision_register_autoload() {
  static $loaded = FALSE;
  if (!$loaded) {
    $loaded = TRUE;
    provision_autoload_register_prefix('Provision_', dirname(__FILE__));
  }
}

function provision_txp_drush_help($section) {
  switch ($section) {
    case 'error:PROVISION_TXP_INSTALL_FAILED' :
      return dt('Could not complete Textpattern installation.');
    case 'error:PROVISION_TXP_PHP_TOO_OLD' :
      return dt('No PHP >= 8.4 binary is available; TXP support requires it (enforced, no per-site PHP selection).');
    case 'error:PROVISION_TXP_SKELETON_MISSING' :
      return dt('The platform ships no sites/site1 multisite skeleton; cannot materialise the site tree.');
    case 'error:PROVISION_TXP_SITES_EXIST' :
      return dt('Textpattern sites still exist on this platform; delete them first.');
    case 'error:PROVISION_TXP_UPGRADE_BAD_SOURCE' :
      return dt('The source of a Textpattern upgrade must be a Textpattern site context.');
    case 'error:PROVISION_TXP_UPGRADE_BAD_TARGET' :
      return dt('The target of a Textpattern upgrade must be a Textpattern platform carrying a newer core, with the new uri free on it.');
    case 'error:PROVISION_TXP_UPGRADE_VERSION_UNREADABLE' :
      return dt('The source site database carries no readable version preference; the update chain would replay every historical step.');
    case 'error:PROVISION_TXP_UPGRADE_VERSION_TOO_OLD' :
      return dt('The source site is older than the supported upgrade floor (4.7.2).');
    case 'error:PROVISION_TXP_UPGRADE_LAYOUT' :
      return dt('The source site is not laid out as a multisite site the update chain can be run against safely.');
    case 'error:PROVISION_TXP_UPGRADE_CUSTOM_STEPS' :
      return dt('The target core carries third-party post-update scripts; they are not part of a supported upgrade.');
    case 'error:PROVISION_TXP_UPGRADE_CHAIN_FAILED' :
      return dt('Textpattern\'s own update chain failed on the copy.');
    case 'error:PROVISION_TXP_UPGRADE_STRUCTURE' :
      return dt('The upgraded copy\'s schema does not carry every table, column and index the target core declares.');
    case 'error:PROVISION_TXP_RENAME_BAD_NAME' :
      return dt('The new uri for a Textpattern rename must be a free, plausible host name on the same platform.');
    case 'error:PROVISION_TXP_RENAME_FAILED' :
      return dt('Could not rename the Textpattern site.');
    case 'error:PROVISION_TXP_CLONE_VERSION_MISMATCH' :
      return dt('Clone requires the same Textpattern release on both sides; use the Upgrade task to move a site onto a newer core.');
  }
}

/**
 * Implements hook_drush_engine_type_info().
 */
function provision_txp_drush_engine_type_info() {
  return array('txp' => array());
}

function provision_txp_drush_engine_txp() {
  $engines = array();
  $engines['clear'] = array();
  $engines['deploy'] = array();
  $engines['install'] = array();
  $engines['packages'] = array();
  $engines['verify'] = array();
  return $engines;
}

/**
 * Implements hook_provision_config_load_templates().
 *
 * The zero-shared-edit vhost seam: when the http service renders a site vhost
 * for a TXP platform, swap in the TXP templates (per-site docroot at
 * sites/<uri>/public + the TXP location contract inline -- the shared
 * nginx_vhost_common.conf is Drupal-shaped end to end and is NOT addable-to).
 * Exact-class match on purpose: subclasses (subdir vhosts etc.) keep their own
 * templates until they get a ruled TXP variant.
 */
function provision_txp_provision_config_load_templates($config) {
  if (!is_object($config)) {
    return array();
  }
  // Class check FIRST: Provision_Config::__get proxies unknown properties to
  // the context (and has no __isset -- isset() is always FALSE), so only read
  // ->root once we know this is a vhost config.
  $class = get_class($config);
  if ($class !== 'Provision_Config_Nginx_Site' && $class !== 'Provision_Config_Nginx_Ssl_Site') {
    return array();
  }
  // A hook-supplied template OUTRANKS the class's own selection
  // (Provision_Config::load_template() consults hooks before $this->template),
  // and Provision_Config_Http_Site::process() expresses "site disabled" by
  // swapping $this->template to the disabled vhost. Returning a template here
  // for a disabled site would therefore keep it SERVING. Stand aside.
  if (!$config->site_enabled) {
    return array();
  }
  $root = $config->root;
  if (!is_string($root) || $root === '' || !provision_platform_is_txp($root)) {
    return array();
  }
  $base = dirname(__FILE__) . '/templates';
  if ($class === 'Provision_Config_Nginx_Site') {
    return array($base . '/vhost_txp.tpl.php');
  }
  return array($base . '/vhost_ssl_txp.tpl.php');
}

/**
 * Pick the enforced PHP CLI binary for TXP shims (>= 8.4 floor).
 *
 * No per-site or per-instance PHP selection for TXP (enforced, unlike Drupal):
 * the running backend CLI when it already satisfies the floor, else the newest
 * installed /opt/phpNN >= 8.4. FALSE when the box cannot satisfy the floor --
 * callers refuse the task.
 */
function _provision_txp_php_bin() {
  if (version_compare(PHP_VERSION, '8.4.0', '>=') && defined('PHP_BINARY') && PHP_BINARY) {
    return PHP_BINARY;
  }
  $candidates = array('/opt/php86/bin/php', '/opt/php85/bin/php', '/opt/php84/bin/php');
  foreach ($candidates as $bin) {
    if (is_executable($bin)) {
      return $bin;
    }
  }
  return FALSE;
}

/**
 * Does this TXP site exist on disk? (The settings.php-probe analogue.)
 */
function _provision_txp_site_exists() {
  return is_readable(d()->site_path . '/private/config.php');
}

/**
 * Was this site never installed at all?
 *
 * An install refused in its validate hook (a files store still at the name,
 * the PHP floor) leaves no site directory: it is the first thing the install
 * makes. Its Delete then has nothing to copy (the safety copy cannot enter
 * the directory and the whole task ended in an error, the record stranded),
 * no database to drop and no store of its own (one at its name is another
 * site's). A site with a directory, whatever its state, was installed and
 * keeps every step.
 */
function _provision_txp_site_never_installed() {
  if (d()->type !== 'site') {
    return FALSE;
  }
  return !is_dir(d()->site_path);
}

/**
 * Resolve the Textpattern core version string (e.g. "4.9.1").
 *
 * Parses $thisversion out of the shared core -- a codebase fact, no DB and no
 * CMS bootstrap needed, valid for platform contexts. The 4.9 line declares it
 * in lib/constants.php; the 4.8 line (an adopted site's core, or an older
 * platform staged as an upgrade source) declares it in textpattern/index.php,
 * so that file is read when constants.php carries no version.
 */
function _provision_txp_get_version($root = NULL) {
  if (is_null($root)) {
    $root = d()->root;
  }
  $version = '';
  $candidates = array(
    $root . '/textpattern/lib/constants.php',
    $root . '/textpattern/index.php',
  );
  foreach ($candidates as $file) {
    if (!is_readable($file)) {
      continue;
    }
    $data = file_get_contents($file);
    if (preg_match("/\\\$thisversion\\s*=\\s*'([^']+)'/", $data, $match)) {
      $version = $match[1];
      break;
    }
  }
  return $version;
}

/**
 * The folders of a Textpattern site that a copy of it needs for itself.
 *
 * The two web roots and what the site writes to
 * (provision_refuse_folder_elsewhere()). A private folder that is a link is
 * not among them: the copy's deploy puts a folder of the copy's own in its
 * place (_provision_txp_deploy_materialise_private()).
 */
function _provision_txp_own_folders() {
  return array('public', 'public/files', 'public/images', 'public/themes', 'admin', 'admin/plugins', 'tmp');
}

/**
 * Find the TXP sites on this platform: sites/<name>/private/config.php.
 *
 * The shipped sites/site1 skeleton carries only config-dist.php and never
 * matches. Returns uri => uri, the provision_drupal_find_sites() shape.
 */
function provision_txp_find_sites($root = NULL) {
  if (is_null($root)) {
    $root = d()->root;
  }
  $sites = array();
  $configs = glob(_provision_glob_quote($root) . '/sites/*/private/config.php');
  if (is_array($configs)) {
    foreach ($configs as $config) {
      $dir = dirname(dirname($config));
      $uri = basename($dir);
      // Skip revert artefacts (<uri>.restore / <uri>.original): they carry a
      // full config.php but are NOT sites. Counting them would deadlock
      // platform delete and report phantom sites to the frontend; they are the
      // leftover subsystem's business, not ours. Symlinked site dirs are
      // skipped for the same reason the Drupal scan skips them.
      if (preg_match('/\.(restore|original)$/', $uri) || is_link($dir)) {
        continue;
      }
      $sites[$uri] = $uri;
    }
  }
  return $sites;
}

/**
 * Re-render private/config.php from the site's own drushrc.php.
 *
 * For a site directory a failed replacing deploy has just swapped back, or a
 * failed rename has just moved back: the credentials are read from that
 * drushrc.php into locals, never from the 'site' option context (see
 * drush_provision_txp_pre_provision_deploy_rollback() for why that context
 * cannot be trusted there).
 *
 * @param string $done
 *   The log row for a re-rendered file; the deploy's own when empty.
 */
function _provision_txp_config_from_drushrc($done = '') {
  $creds = _provision_txp_drushrc_creds(d()->site_path . '/drushrc.php');
  if (!empty($creds)) {
    $data = array_merge((array) drush_get_context('site'), $creds);
    $config = new Provision_Config_Txp_Settings(d()->name, $data);
    $config->write();
    drush_log(($done !== '') ? $done : dt('Restored the original database credentials in private/config.php after the failed deploy.'), 'ok');
    return;
  }
  drush_log(dt('Could not read the original credentials from @rc; run Verify on this site to re-render private/config.php.',
    array('@rc' => d()->site_path . '/drushrc.php')), 'warning');
}

/**
 * Read the db credentials out of a persisted site drushrc.php into an array.
 *
 * Regex parse (no include, so the file's $_SERVER side effects never run).
 * Returns the db_* subset found, or an empty array. Used where the credentials
 * must NOT pass through the 'site' option context -- notably the deploy
 * rollback, where that context already holds the credentials of a database
 * that is about to be dropped.
 */
function _provision_txp_drushrc_creds($drushrc) {
  $creds = array();
  if (!is_readable($drushrc)) {
    return $creds;
  }
  $body = file_get_contents($drushrc);
  if ($body === FALSE) {
    return $creds;
  }
  foreach (array('db_type', 'db_user', 'db_passwd', 'db_host', 'db_name', 'db_port') as $key) {
    if (preg_match('/\\$options\\s*\\[\\s*[\'"]' . $key . '[\'"]\\s*\\]\\s*=\\s*[\'"]([^\'"]*)[\'"]/', $body, $m)) {
      $creds[$key] = $m[1];
    }
  }
  return $creds;
}

/**
 * Does this table exist in the connected database?
 *
 * A probe that cannot fail OPEN: '_' is a single-character LIKE wildcard, so
 * SHOW TABLES LIKE 'txp_token' can match more than one table and a
 * num_rows === 1 test would silently skip the work the caller gates on it.
 */
function _provision_txp_table_exists($mysqli, $table) {
  $stmt = $mysqli->prepare("SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = ?");
  $stmt->bind_param('s', $table);
  $stmt->execute();
  $stmt->bind_result($count);
  $stmt->fetch();
  $stmt->close();
  return (int) $count === 1;
}

/**
 * Clear the three session-bearing tables.
 *
 * Shared by the deploy engine and the rename command. txp_token, txp_log and
 * txp_discuss_nonce are stale at best and live-and-dangerous at worst on any
 * site that has just moved; nothing in them is content. blog_uid, txp_image
 * ids and every AUTO_INCREMENT are untouched: identity and content are not
 * what moves.
 */
function _provision_txp_truncate_sessions($mysqli, $prefix = '') {
  foreach (array('txp_token', 'txp_log', 'txp_discuss_nonce') as $name) {
    $table = $prefix . $name;
    if (_provision_txp_table_exists($mysqli, $table)) {
      $mysqli->query("TRUNCATE TABLE `" . $mysqli->real_escape_string($table) . "`");
    }
  }
}

/**
 * Rotate every user's session nonce; returns the number of rows rotated.
 *
 * A live login cookie authenticates against the STORED nonce (txp_auth.php),
 * so a site that now answers at another name -- or a copy of it that answers
 * anywhere at all -- must invalidate every cookie minted against the old one.
 * Passwords are not touched. The new nonce must not be guessable, though:
 * Textpattern's public side accepts a txp_login_public cookie that carries
 * part of md5(nonce), so a predictable nonce would let anyone make one. Each
 * comes from the system's secure random source, 32 hex characters as before.
 */
function _provision_txp_rotate_nonces($mysqli, $prefix = '') {
  $users = $prefix . 'txp_users';
  if (!_provision_txp_table_exists($mysqli, $users)) {
    return 0;
  }
  $quoted = '`' . $mysqli->real_escape_string($users) . '`';
  $rs = $mysqli->query("SELECT user_id FROM " . $quoted);
  if ($rs === FALSE) {
    return 0;
  }
  $ids = array();
  while ($row = $rs->fetch_row()) {
    $ids[] = (int) $row[0];
  }
  $rotated = 0;
  $stmt = $mysqli->prepare("UPDATE " . $quoted . " SET nonce = ? WHERE user_id = ?");
  foreach ($ids as $id) {
    $nonce = bin2hex(provision_random_bytes(16));
    $stmt->bind_param('si', $nonce, $id);
    $stmt->execute();
    $rotated++;
  }
  $stmt->close();
  return $rotated;
}

/**
 * Re-point every uri-bound and path-bound preference at THIS site.
 *
 * Shared by the deploy engine (clone/restore/rename/upgrade) and the rename
 * command, which must produce byte-identical results: a site that answers at a
 * new name or from a new directory has exactly these six rows to move, and two
 * writers drifting apart is how one of them silently stops moving a row.
 *
 * A missing row updates nothing and is NOT an error to mysqli; Textpattern's
 * checkPrefsIntegrity() would then recreate it from defaults on the next admin
 * login -- and the siteurl default is the ADMIN hostname, i.e. the site would
 * start composing links to the wrong host. Missing rows are therefore created
 * here with core's own metadata (core.prefs: type, event, html, position;
 * collection and user_name are '' for all six, which is what makes them global
 * prefs rather than per-user overrides).
 *
 * Returns array('created' => array(), 'missing' => array()) -- 'missing' being
 * the rows that could be neither updated nor created. The caller logs; this
 * helper never writes to the task log, so both callers keep their own wording.
 */
function _provision_txp_repoint_uri($mysqli, $uri, $site_path, $prefix = '') {
  $out = array('created' => array(), 'missing' => array());
  $prefs = array(
    'siteurl' => $uri,
    'path_to_site' => $site_path . '/public',
    'file_base_path' => $site_path . '/public/files',
    'tempdir' => $site_path . '/tmp',
    // Source-bound and PHP is include()d from it on every public request.
    'plugin_cache_dir' => '',
    // Never inherit a debug/testing status: it publishes trace + SQL detail.
    'production_status' => 'live',
  );
  $pref_meta = array(
    'siteurl' => array(0, 'site', 'text_input', 40),
    'path_to_site' => array(2, 'publish', 'text_input', 0),
    'file_base_path' => array(0, 'admin', 'text_input', 40),
    'tempdir' => array(0, 'admin', 'text_input', 80),
    'plugin_cache_dir' => array(0, 'admin', 'text_input', 100),
    'production_status' => array(0, 'site', 'prod_levels', 80),
  );
  $table = $prefix . 'txp_prefs';
  $quoted = '`' . $mysqli->real_escape_string($table) . '`';

  $upd = $mysqli->prepare("UPDATE " . $quoted . " SET val = ? WHERE name = ?");
  $missing = array();
  foreach ($prefs as $name => $val) {
    $upd->bind_param('ss', $val, $name);
    $upd->execute();
    if ($mysqli->affected_rows === 0) {
      $rs = $mysqli->query("SELECT COUNT(*) FROM " . $quoted . " WHERE name = '" . $mysqli->real_escape_string($name) . "'");
      $row = ($rs !== FALSE) ? $rs->fetch_row() : array(0);
      if ((int) $row[0] === 0) {
        $missing[] = $name;
      }
    }
  }

  if (!empty($missing)) {
    // A schema this block does not understand (an adopted site whose
    // txp_prefs predates the collection column) must degrade to the caller's
    // report, never fail: mysqli throws on a statement that will not prepare.
    $ins = NULL;
    try {
      $ins = $mysqli->prepare("INSERT INTO " . $quoted . " (name, val, type, event, collection, html, position, user_name) VALUES (?, ?, ?, ?, '', ?, ?, '')");
    }
    catch (Exception $e) {
      $ins = NULL;
    }
    $unfixable = array();
    foreach ($missing as $name) {
      if (!isset($pref_meta[$name]) || !is_object($ins)) {
        $unfixable[] = $name;
        continue;
      }
      $val = $prefs[$name];
      $type = (int) $pref_meta[$name][0];
      $event = $pref_meta[$name][1];
      $html = $pref_meta[$name][2];
      $position = (int) $pref_meta[$name][3];
      try {
        $ins->bind_param('ssissi', $name, $val, $type, $event, $html, $position);
        $ins->execute();
      }
      catch (Exception $e) {
        // Swallowed on purpose: the existence test below is the verdict. A row
        // created in the meantime (TXP's integrity check racing this helper)
        // fails the INSERT on the primary key and is still exactly the state
        // this block wants.
      }
      // Re-assert the value whatever the INSERT did.
      $upd->bind_param('ss', $val, $name);
      $upd->execute();
      $rs = $mysqli->query("SELECT COUNT(*) FROM " . $quoted . " WHERE name = '" . $mysqli->real_escape_string($name) . "'");
      $row = ($rs !== FALSE) ? $rs->fetch_row() : array(0);
      if ((int) $row[0] > 0) {
        $out['created'][] = $name;
      }
      else {
        $unfixable[] = $name;
      }
    }
    if (is_object($ins)) {
      $ins->close();
    }
    $missing = $unfixable;
  }
  $upd->close();
  $out['missing'] = $missing;
  return $out;
}

/**
 * The running site context's db credentials, ready for a mysqli connect.
 *
 * The same five values every TXP engine reads (install/verify/deploy), in one
 * place: the persisted values are urlencoded, so they are decoded here and
 * never re-decoded by the caller.
 */
function _provision_txp_site_creds() {
  _provision_txp_ensure_db_creds_loaded();
  return array(
    'db_user' => urldecode(drush_get_option('db_user', '', 'site')),
    'db_passwd' => urldecode(drush_get_option('db_passwd', '', 'site')),
    'db_host' => drush_get_option('db_host', 'localhost', 'site'),
    'db_port' => drush_get_option('db_port', '', 'site'),
    'db_name' => drush_get_option('db_name', '', 'site'),
  );
}

/**
 * The same five values read out of ANOTHER site's persisted drushrc.php.
 *
 * For the flows that must act on a site which is not the running context (the
 * upgrade copy, whose credentials must never be written into this process's
 * 'site' context -- that context still holds the SOURCE's, and a rollback
 * reading it would drop the source's database).
 */
function _provision_txp_creds_from_drushrc($drushrc) {
  $raw = _provision_txp_drushrc_creds($drushrc);
  if (empty($raw['db_name']) || empty($raw['db_user'])) {
    return array();
  }
  return array(
    'db_user' => urldecode($raw['db_user']),
    'db_passwd' => isset($raw['db_passwd']) ? urldecode($raw['db_passwd']) : '',
    'db_host' => isset($raw['db_host']) && $raw['db_host'] !== '' ? $raw['db_host'] : 'localhost',
    'db_port' => isset($raw['db_port']) ? $raw['db_port'] : '',
    'db_name' => $raw['db_name'],
  );
}

/**
 * The site directories the alias file of $uri records, read without d().
 *
 * d() keeps every context it loads for the life of the process, and a task's
 * provision-save rewrites the alias in a subprocess: a context loaded here
 * from a leftover alias would stay the leftover's (its db server, its
 * platform) for every later d() of that name in this process. The file is
 * included in this function's scope, the way Drush loads an alias file.
 * Returns the recorded site_path and the recorded root's sites/<uri>, as far
 * as they are set; an empty array when the file holds no record of $uri.
 */
function _provision_txp_alias_site_dirs($uri) {
  $aliases = array();
  $file = drush_server_home() . '/.drush/' . $uri . '.alias.drushrc.php';
  if (!is_file($file) || (@include $file) === FALSE || !isset($aliases[$uri]) || !is_array($aliases[$uri])) {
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
 * The record an alias file holds for $name, read from the file: exactly one
 * record keyed $name in a plain file (never a link), else array(). The name
 * must have an alias name's shape, so no path is ever built from content.
 */
function _provision_txp_alias_record($name) {
  if (!is_string($name) || !preg_match('/^[A-Za-z0-9][A-Za-z0-9._-]*$/', $name)) {
    return array();
  }
  $file = drush_server_home() . '/.drush/' . $name . '.alias.drushrc.php';
  if (!is_file($file) || is_link($file)) {
    return array();
  }
  $aliases = _provision_txp_alias_file_records($file);
  if (!is_array($aliases) || count($aliases) !== 1 || !isset($aliases[$name]) || !is_array($aliases[$name])) {
    return array();
  }
  return $aliases[$name];
}

/**
 * Every record an alias file holds, included in this function's own scope
 * the way Drush loads one; FALSE when the file cannot be read.
 */
function _provision_txp_alias_file_records($file) {
  $aliases = array();
  if ((@include $file) === FALSE || !is_array($aliases)) {
    return FALSE;
  }
  return $aliases;
}

/**
 * The names a record lists as its extra Drush aliases, '@' stripped: a save
 * keeps them as an array, a rename hands them over as a comma list.
 */
function _provision_txp_record_extras($record) {
  $list = isset($record['drush_aliases']) ? $record['drush_aliases'] : array();
  if (is_string($list)) {
    $list = explode(',', $list);
  }
  $names = array();
  foreach (is_array($list) ? $list : array() as $name) {
    if (is_string($name) && ($name = ltrim(trim($name), '@')) !== '') {
      $names[] = $name;
    }
  }
  return array_values(array_unique($names));
}

/**
 * The site directories a record names: its site_path, and its root's
 * sites/<the uri it records>.
 */
function _provision_txp_record_site_dirs($record) {
  $dirs = array();
  if (isset($record['site_path']) && is_string($record['site_path']) && $record['site_path'] !== '') {
    $dirs[] = $record['site_path'];
  }
  if (isset($record['root']) && is_string($record['root']) && $record['root'] !== ''
    && isset($record['uri']) && is_string($record['uri']) && $record['uri'] !== '') {
    $dirs[] = rtrim($record['root'], '/') . '/sites/' . $record['uri'];
  }
  return array_values(array_unique($dirs));
}

/**
 * Whether every directory in $dirs is gone; never for an empty list. One
 * that resolves to $made, the directory this command moved the site into,
 * counts as gone: a holder on the site's own platform recorded it.
 */
function _provision_txp_dirs_gone($dirs, $made = '') {
  if (empty($dirs)) {
    return FALSE;
  }
  clearstatcache();
  $made_real = ($made !== '') ? realpath($made) : FALSE;
  foreach ($dirs as $dir) {
    if (!file_exists($dir)) {
      continue;
    }
    if ($made_real === FALSE || realpath($dir) !== $made_real) {
      return FALSE;
    }
  }
  return TRUE;
}

/**
 * The stale holder's own extra alias files, read in validate before anything
 * moves: name => the file's md5 and the directories its record names.
 *
 * An extra alias file is the holder's whole record saved under another name,
 * so once the stale alias goes it would stay as a dead copy of the holder's
 * settings, naming the new site's directory when the holder sat on the same
 * platform. One qualifies only as a plain file holding exactly one site
 * record of the stale record's uri, every directory it names gone, and no
 * live site listing the name (one pass over the account's alias files; a
 * file that cannot be read keeps every candidate). Anything else stays.
 */
function _provision_txp_stale_extras($new_uri) {
  $stale = _provision_txp_alias_record($new_uri);
  if (empty($stale) || !isset($stale['uri']) || !is_string($stale['uri']) || $stale['uri'] === '') {
    return array();
  }
  $home = drush_server_home() . '/.drush/';
  $found = array();
  foreach (_provision_txp_record_extras($stale) as $name) {
    if ($name === $new_uri || $name === $stale['uri']) {
      continue;
    }
    $record = _provision_txp_alias_record($name);
    if (!isset($record['context_type']) || $record['context_type'] !== 'site'
      || !isset($record['uri']) || $record['uri'] !== $stale['uri']) {
      continue;
    }
    $dirs = _provision_txp_record_site_dirs($record);
    if (_provision_txp_dirs_gone($dirs)) {
      $found[$name] = array('md5' => md5_file($home . $name . '.alias.drushrc.php'), 'dirs' => $dirs);
    }
  }
  if (empty($found)) {
    return array();
  }
  $files = glob($home . '*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    $base = basename($file, '.alias.drushrc.php');
    if ($base === $new_uri || isset($found[$base])) {
      continue;
    }
    $text = @file_get_contents($file);
    if ($text === FALSE) {
      return array();
    }
    foreach (array_keys($found) as $name) {
      // The bare name: a record may list it as '@name' or ' name'.
      if (strpos($text, $name) === FALSE) {
        continue;
      }
      $records = _provision_txp_alias_file_records($file);
      if (!is_array($records)) {
        unset($found[$name]);
        continue;
      }
      foreach ($records as $record) {
        if (is_array($record) && in_array($name, _provision_txp_record_extras($record), TRUE)
          && !_provision_txp_dirs_gone(_provision_txp_record_site_dirs($record))) {
          unset($found[$name]);
          break;
        }
      }
    }
  }
  return $found;
}

/**
 * Remove the stale holder's extra alias files validate collected under the
 * option $option, each only while its file is unchanged and every directory
 * it names is still gone (or is $made). Never fatal: no context this
 * command saves is built on them.
 */
function _provision_txp_remove_stale_extras($new_uri, $option, $made = '') {
  $extras = drush_get_option($option, array());
  $home = drush_server_home() . '/.drush/';
  foreach (is_array($extras) ? $extras : array() as $name => $facts) {
    $extra_file = $home . $name . '.alias.drushrc.php';
    clearstatcache();
    if (!is_file($extra_file) || is_link($extra_file)) {
      continue;
    }
    if (!is_array($facts) || !isset($facts['md5'], $facts['dirs']) || md5_file($extra_file) !== $facts['md5']
      || !_provision_txp_dirs_gone($facts['dirs'], $made)) {
      drush_log(dt('Kept !name, an extra alias of the stale !uri alias: it changed since validate.',
        array('!name' => $name, '!uri' => $new_uri)), 'notice');
      continue;
    }
    @unlink($extra_file);
    clearstatcache();
    if (file_exists($extra_file)) {
      drush_log(dt('Could not remove !name, an extra alias of the stale !uri alias.',
        array('!name' => $name, '!uri' => $new_uri)), 'warning');
      continue;
    }
    drush_log(dt('Removed !name, an extra alias of the stale !uri alias.',
      array('!name' => $name, '!uri' => $new_uri)), 'ok');
  }
}

/**
 * Do two sites' credentials name one and the same database?
 *
 * The name alone does not tell. A copy placed on another database server
 * takes a name from its own uri, checked for collisions on that server only,
 * so it can carry the source's name there and still be a database of its
 * own. The same name on the same server is the same database. The server is
 * the same when both sides name one db server context, or when any place
 * one side records its database at is a place the other records too (see
 * _provision_txp_db_side()). Only a pair whose servers are told apart counts
 * as two databases, so a teardown never reaches the source's on a guess.
 *
 * @param array $a
 *   One side, as _provision_txp_db_side() returns it.
 * @param array $b
 *   The other side.
 */
function _provision_txp_same_database($a, $b) {
  if ($a['db_name'] === '' || $a['db_name'] !== $b['db_name']) {
    return FALSE;
  }
  if ($a['server'] !== '' && $a['server'] === $b['server']) {
    return TRUE;
  }
  $shared = array_intersect($a['endpoints'], $b['endpoints']);
  return !empty($shared);
}

/**
 * One side of _provision_txp_same_database(), for a site context.
 *
 * The database name from the credentials, the name of the site's db server
 * context, and every place its database is recorded at: the host and port
 * the credentials name (an empty port also at the server's own port), and
 * the server context's remote_host and db_port, which is where the db
 * service connects to create or drop it. 'bound' tells whether the two
 * agree: whether the server context is a server the credentials name, so
 * its db service reaches the database they record.
 */
function _provision_txp_db_side($creds, $context) {
  $host = isset($creds['db_host']) ? $creds['db_host'] : '';
  $port = isset($creds['db_port']) ? trim((string) $creds['db_port']) : '';
  $named = _provision_txp_db_endpoints($host, $port);
  $side = array(
    'db_name' => isset($creds['db_name']) ? (string) $creds['db_name'] : '',
    'server' => '',
    'endpoints' => $named,
    'bound' => FALSE,
  );
  $server = (is_object($context) && isset($context->db_server)) ? $context->db_server : NULL;
  if (is_object($server)) {
    if (isset($server->name) && is_string($server->name)) {
      $side['server'] = strtolower(ltrim($server->name, '@'));
    }
    $server_port = isset($server->db_port) ? trim((string) $server->db_port) : '';
    if ($port === '' && $server_port !== '') {
      $named = array_merge($named, _provision_txp_db_endpoints($host, $server_port));
    }
    $reached = array();
    if (isset($server->remote_host) && is_string($server->remote_host) && $server->remote_host !== '') {
      $reached = _provision_txp_db_endpoints($server->remote_host, $server_port);
    }
    $side['endpoints'] = array_merge($named, $reached);
    $side['bound'] = (count(array_intersect($named, $reached)) > 0);
  }
  $side['endpoints'] = array_values(array_unique($side['endpoints']));
  return $side;
}

/**
 * The places a recorded db host and port reach a server at, as keys.
 *
 * An empty or non-numeric port is MySQL's default, 3306, as every client
 * here reads it. A host provision counts as this machine
 * (provision_is_local_host(): localhost, 127.0.0.1, its own name), any other
 * 127.x address and ::1 are keyed by the port alone. 'localhost' is the
 * socket, where a client never reads the port: it reaches the local server
 * on 3306 and is keyed at the port recorded beside it too. Any other host is
 * keyed by its name and by the address it resolves to.
 */
function _provision_txp_db_endpoints($host, $port) {
  $host = strtolower(trim((string) $host, " \t[]"));
  if ($host === '') {
    $host = 'localhost';
  }
  $port = trim((string) $port);
  $port = (preg_match('/^[0-9]+$/', $port) && (int) $port > 0) ? (string) (int) $port : '3306';
  if ($host === 'localhost' || $host === '::1' || preg_match('/^127\.[0-9.]+$/', $host)
    || provision_is_local_host($host)) {
    $keys = array('local:' . $port);
    if ($host === 'localhost') {
      $keys[] = 'local:3306';
    }
    return array_values(array_unique($keys));
  }
  $keys = array($host . ':' . $port);
  $ip = gethostbyname($host);
  if (is_string($ip) && $ip !== $host && preg_match('/^[0-9.]+$/', $ip)) {
    $keys[] = $ip . ':' . $port;
  }
  return $keys;
}

/**
 * Open a mysqli connection to a TXP site database, or return FALSE.
 *
 * The layer's DB idiom in one function: exception mode (so a dead connection
 * is never a silently FALSE query handle), utf8mb4, and the driver message
 * handed back through $error for the caller to phrase. Bootstrap-free -- no
 * CMS code and no drush bootstrap is involved in any TXP DB read.
 */
function _provision_txp_db_connect($creds, &$error) {
  $error = '';
  if (empty($creds['db_name']) || empty($creds['db_user'])) {
    $error = dt('no database credentials');
    return FALSE;
  }
  mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);
  try {
    $mysqli = mysqli_init();
    $mysqli->real_connect(
      $creds['db_host'],
      $creds['db_user'],
      $creds['db_passwd'],
      $creds['db_name'],
      empty($creds['db_port']) ? 3306 : (int) $creds['db_port']
    );
    $mysqli->set_charset('utf8mb4');
  }
  catch (Exception $e) {
    $error = $e->getMessage();
    return FALSE;
  }
  return $mysqli;
}

/**
 * The Textpattern version recorded in a site's database, or '' when absent.
 *
 * The global 'version' pref (user_name = '') is what Textpattern's own update
 * chain compares against the codebase's $thisversion, so it -- never the
 * platform's core version -- is the site's real schema level.
 */
function _provision_txp_db_version($mysqli, $prefix = '') {
  $table = $prefix . 'txp_prefs';
  if (!_provision_txp_table_exists($mysqli, $table)) {
    return '';
  }
  $version = '';
  $result = $mysqli->query("SELECT val FROM `" . $mysqli->real_escape_string($table) . "` WHERE name = 'version' AND user_name = ''");
  if ($result !== FALSE && ($row = $result->fetch_row())) {
    $version = trim((string) $row[0]);
  }
  return $version;
}

/**
 * The table prefix a site's config.php declares, '' when it declares none.
 *
 * Regex, never an include: config.php opens a database connection at include
 * time. The provision settings writer always emits an empty prefix, but an
 * adopted site may carry one and every schema read has to honour it.
 *
 * The value is the one thing in this layer that becomes part of an SQL
 * identifier while coming from a file rather than from code, and identifiers
 * are backtick-quoted -- which real_escape_string does not neutralise. So the
 * seam that reads it is also the seam that refuses anything but a plain
 * identifier: on a mismatch the task is failed and '' is returned, so no caller
 * can interpolate the value it was refused.
 */
function _provision_txp_config_prefix($config_php) {
  if (!is_readable($config_php)) {
    return '';
  }
  $body = file_get_contents($config_php);
  if ($body !== FALSE
    && preg_match('/\\$txpcfg\\s*\\[\\s*[\'"]table_prefix[\'"]\\s*\\]\\s*=\\s*[\'"]([^\'"]*)[\'"]/', $body, $m)) {
    if (!preg_match('/^[A-Za-z0-9_]*$/', $m[1])) {
      drush_set_error('PROVISION_TXP_BAD_PREFIX',
        dt('The table prefix declared in !file is not a plain identifier ("!prefix"); every query this layer builds from it would name something else. Correct table_prefix before running this task.',
        array('!file' => $config_php, '!prefix' => $m[1])));
      return '';
    }
    return $m[1];
  }
  return '';
}

/**
 * Generate the per-site private/config.php from the settings template.
 */
function _provision_txp_create_settings_file() {
  $config = new Provision_Config_Txp_Settings(d()->name, drush_get_context('site'));
  $config->write();
}

/**
 * Reload persisted site options (db credentials + installed flag).
 *
 * Same problem and same cure as the Backdrop layer: the db creds enter the
 * 'site' context only at install; later tasks must reload them from the
 * persisted site drushrc.php (regex, no include) before any re-render, or the
 * config.php re-render blanks the DB connection. Namespaced copy rather than a
 * cross-commandfile call so the layers stay independent.
 */
function _provision_txp_ensure_db_creds_loaded() {
  if (d()->type !== 'site') {
    return;
  }
  if (drush_get_option('db_name', '', 'site') && drush_get_option('db_passwd', '', 'site')) {
    return;
  }
  $drushrc = d()->site_path . '/drushrc.php';
  if (!is_readable($drushrc)) {
    return;
  }
  $body = file_get_contents($drushrc);
  if ($body === FALSE) {
    return;
  }
  foreach (array('db_type', 'db_user', 'db_passwd', 'db_host', 'db_name', 'db_port') as $key) {
    if (drush_get_option($key, '', 'site')) {
      continue;
    }
    if (preg_match('/\\$options\\s*\\[\\s*[\'"]' . $key . '[\'"]\\s*\\]\\s*=\\s*[\'"]([^\'"]*)[\'"]/', $body, $m)) {
      drush_set_option($key, $m[1], 'site');
    }
  }
  if (!drush_get_option('installed')
    && preg_match('/\\$options\\s*\\[\\s*[\'"]installed[\'"]\\s*\\]\\s*=\\s*(TRUE|true|1)\\s*;/', $body)) {
    drush_set_option('installed', TRUE, 'site');
  }
}

/**
 * Drop a BOA control INI from a Textpattern tree, and its dir while empty.
 *
 * Textpattern never reads boa_site_control.ini or boa_platform_control.ini
 * (private/config.php loads none of BOA's global PHP), so BOA no longer seeds
 * either of them; this clears what an earlier release, the nightly or
 * an old archive left. Both names go whatever they hold: nothing reads them
 * here, and BOA's own nightly uncommented lines in them, so their content
 * says nothing about intent. The directory goes only when that leaves it
 * empty, so nothing else in it is ever lost.
 * A link at the directory is left alone; a link at a file name goes as a link.
 * Raw unlink()/rmdir() with ok/advisory rows on purpose: a provision_file()
 * ->fail() logs a warning, and one warning row colours the whole task.
 * Namespaced copy of the Grav layer's helper so the layers stay independent.
 *
 * @param string $dir
 *   The directory (sites/<uri>/modules, sites/all/modules, ...).
 * @param string $ini
 *   boa_site_control.ini or boa_platform_control.ini; '' drops only an empty
 *   directory.
 */
function _provision_txp_drop_boa_ini_dir($dir, $ini) {
  if (is_link($dir) || !is_dir($dir) || is_link(dirname($dir))) {
    return;
  }
  $files = ($ini === '') ? array() : array('default.' . $ini, $ini);
  foreach ($files as $file) {
    $path = $dir . '/' . $file;
    if (!is_link($path) && !is_file($path)) {
      continue;
    }
    if (@unlink($path)) {
      drush_log(dt('Removed @path: Textpattern sites have no BOA control INI.', array('@path' => $path)), 'ok');
    }
    else {
      drush_log(dt('Could not remove @path.', array('@path' => $path)), 'advisory');
    }
  }
  clearstatcache();
  $entries = @scandir($dir);
  if (is_array($entries) && count($entries) === 2) {
    if (@rmdir($dir)) {
      drush_log(dt('Removed the empty @path.', array('@path' => $dir)), 'ok');
    }
    else {
      drush_log(dt('Could not remove the empty @path.', array('@path' => $dir)), 'advisory');
    }
  }
}

/**
 * Materialise (or repair) the site tree: sites/<uri>/{admin,private,public,tmp}.
 *
 * Copies the platform's shipped sites/site1 skeleton on first run (symlinks
 * preserved -- they are load-bearing), then enforces the ownership model every
 * run: FPM-writable = public/{files,images,themes} + admin/plugins + tmp
 * (group web, 02775); private/ is the credential store (group web for
 * traverse, 0750, config.php itself 0440); everything else stays read-only to
 * the web group. Also recreates the 4 admin symlinks and refreshes the 6-file
 * copy set (upstream's txp-multisite-sync.sh contract) -- the FPM pools all
 * disable symlink(), so the provisioner is the only repair path. A dir found
 * where a symlink belongs (a dereferenced restore) is rebuilt.
 */
function _provision_txp_create_directories() {
  if (d()->type !== 'site') {
    return;
  }
  $site_path = d()->site_path;
  $root = d()->root;

  if (!is_dir($site_path)) {
    $skeleton = $root . '/sites/site1';
    if (!is_dir($skeleton)) {
      return drush_set_error('PROVISION_TXP_SKELETON_MISSING',
        dt('No @skel on this platform; cannot materialise @site.',
        array('@skel' => $skeleton, '@site' => $site_path)));
    }
    // cp -a preserves the relative admin symlinks; provision_file copy would
    // dereference them.
    drush_shell_exec('cp -a %s %s', $skeleton, $site_path);
    if (!is_dir($site_path)) {
      return drush_set_error('PROVISION_TXP_SKELETON_MISSING',
        dt('Copying @skel to @site failed.', array('@skel' => $skeleton, '@site' => $site_path)));
    }
    drush_log(dt('Materialised TXP site tree @site from the platform skeleton.', array('@site' => $site_path)), 'ok');
  }

  $web_group = d('@server_master')->web_group;

  // No BOA control INI on a Textpattern site: clear what an
  // earlier release, the nightly or an old archive left in modules/.
  _provision_txp_drop_boa_ini_dir($site_path . '/modules', 'boa_site_control.ini');

  // The per-site tmp dir (the shared textpattern/tmp must never be used).
  $mkdirs = array(
    $site_path . '/tmp',
    $site_path . '/public/files',
    $site_path . '/public/images',
    $site_path . '/public/images/thumb',
    $site_path . '/public/themes',
    $site_path . '/admin/plugins',
  );
  foreach ($mkdirs as $path) {
    if (!is_dir($path)) {
      provision_file()->mkdir($path)
        ->succeed('Created <code>@path</code>')
        ->fail('Could not create <code>@path</code>', 'DRUSH_PERM_ERROR');
    }
  }

  // The 4 load-bearing admin symlinks (relative, platform-depth-correct).
  $links = array(
    'vendors' => '../../../textpattern/vendors',
    'admin-themes' => '../../../textpattern/admin-themes',
    'preview.css' => '../../../textpattern/preview.css',
    'textpattern.css' => '../../../textpattern/textpattern.css',
  );
  foreach ($links as $name => $target) {
    $path = $site_path . '/admin/' . $name;
    if (is_dir($path) && !is_link($path)) {
      // A dereferenced restore baked a real copy; rebuild the link.
      _provision_recursive_delete($path);
      // 'ok': the copy is gone and the link is rebuilt two lines down. If the
      // rebuild does not happen, the ->fail() below is what reports it.
      drush_log(dt('Removed dereferenced copy at @path (symlink expected).', array('@path' => $path)), 'ok');
    }
    elseif (is_file($path) && !is_link($path)) {
      provision_file()->unlink($path);
    }
    elseif (is_link($path) && (@readlink($path) !== $target || !file_exists($path))) {
      // Dangling, or pointing at another depth: the provisioner is the
      // only repair path (the FPM pools disable symlink()).
      provision_file()->unlink($path);
    }
    if (!is_link($path)) {
      provision_file()->symlink($target, $path)
        ->succeed('Created symlink @path to @target')
        ->fail('Could not create symlink @path to @target');
    }
  }

  // The 6-file copy set (upstream .github/txp-multisite-sync.sh): refresh from
  // the shared core so a core bump propagates. public/index.php and
  // admin/index.php are the site's OWN files (from the skeleton), never synced.
  $copies = array(
    '/admin/textpattern.js' => '/textpattern/textpattern.js',
    '/public/css.php' => '/css.php',
  );
  foreach ($copies as $dest => $src) {
    if (is_readable($root . $src)) {
      $current = is_readable($site_path . $dest) ? md5_file($site_path . $dest) : '';
      if ($current !== md5_file($root . $src)) {
        provision_file()->copy($root . $src, $site_path . $dest)
          ->succeed('Refreshed <code>@path</code> from the shared core')
          ->fail('Could not refresh <code>@path</code>');
      }
    }
  }

  // Ownership model. chmod AFTER chgrp (chgrp strips setgid). The web group
  // where each path really is, decided for the place it lands on: outside
  // the account's tree, the shared one (provision_path_web_group_chgrp()).
  $writable = array(
    $site_path . '/tmp',
    $site_path . '/public/files',
    $site_path . '/public/images',
    $site_path . '/public/images/thumb',
    $site_path . '/public/themes',
    $site_path . '/admin/plugins',
  );
  foreach ($writable as $path) {
    provision_path_web_group_chgrp($path, $web_group)
      ->succeed('Changed group ownership of <code>@path</code> to @gid')
      ->fail('Could not change group ownership of <code>@path</code> to @gid');
  }
  foreach ($writable as $path) {
    provision_file()->chmod($path, 02775)
      ->succeed('Changed permissions of <code>@path</code> to @perm')
      ->fail('Could not change permissions of <code>@path</code> to @perm');
  }
  $private = $site_path . '/private';
  provision_path_web_group_chgrp($private, $web_group)
    ->succeed('Changed group ownership of <code>@path</code> to @gid')
    ->fail('Could not change group ownership of <code>@path</code> to @gid');
  provision_file()->chmod($private, 0750)
    ->succeed('Changed permissions of <code>@path</code> to @perm')
    ->fail('Could not change permissions of <code>@path</code> to @perm');
}

/**
 * Report the packages available on a TXP platform.
 *
 * TXP has no .info modules/profiles; the frontend contract still needs
 * packages['base'], packages['sites-all'] (dereferenced UNGUARDED by
 * hosting_platform.drush.inc -- always emit it) and one synthetic profile row
 * as the platform partition key (distinct short_name 'textpattern', never
 * 'standard': the profile IS what keeps TXP platforms out of the Drupal
 * platform list on the site-create form).
 */
function provision_txp_find_packages() {
  drush_include_engine('txp', 'packages');
  return _provision_txp_packages();
}

/**
 * The site-level package map (TXP: core version only, nothing enabled to map).
 */
function provision_txp_system_map() {
  drush_include_engine('txp', 'packages');
  return _provision_txp_packages();
}

/**
 * Export a TXP site's db credentials into the real process environment.
 *
 * For a shim that includes the config.php of a site which is NOT the running
 * context (the upgrade copy): the running context's own credentials are
 * exported by provision_prepare_environment_subprocess(), and either set is
 * dropped again by provision_clear_environment_subprocess(). The values are
 * raw: the cloaked config.php decodes only the vhost-sourced set.
 */
function _provision_txp_prepare_environment_subprocess($creds) {
  provision_clear_environment_subprocess();
  foreach (array('db_host', 'db_user', 'db_passwd', 'db_name', 'db_port') as $key) {
    if (isset($creds[$key]) && $creds[$key] !== '') {
      putenv($key . '=' . $creds[$key]);
    }
  }
}

/**
 * Mint a TXP password-reset confirmation link for the admin user via the
 * token shim. Returns the full https URL, or FALSE. Lives in the shell (not
 * the reset.login hook file) because the install engine reuses it for the
 * welcome mail.
 */
function _provision_txp_mint_login_link() {
  $php_bin = _provision_txp_php_bin();
  if ($php_bin === FALSE) {
    return FALSE;
  }
  $shim = dirname(__FILE__) . '/txp/resources/txp-token-shim.php';
  $config_php = d()->site_path . '/private/config.php';
  if (!is_readable($config_php)) {
    return FALSE;
  }
  $txpath = d()->root . '/textpattern';
  // The shim includes the site's config.php, which reads the credentials from
  // $_SERVER when they are cloaked: export them into the environment the shim
  // is forked with, as the install shim gets them. A Login reset bootstraps
  // only the platform root, so its 'site' context holds no credentials until
  // they are reloaded from the site's drushrc.php.
  _provision_txp_ensure_db_creds_loaded();
  provision_prepare_environment_subprocess();
  $result = drush_shell_exec('%s %s --txpath=%s --config-php=%s --user=%s',
    $php_bin, $shim, $txpath, $config_php, 'admin');
  provision_clear_environment_subprocess();
  $output = (array) drush_shell_exec_output();
  if (!$result || empty($output)) {
    // 'advisory': visible, but it must not colour the task. Every caller
    // handles the FALSE -- install substitutes a plain admin link in the
    // welcome mail, and reset-login escalates one frame up, where the failure
    // really is the task's result.
    drush_log(dt('Token shim failed: !out', array('!out' => implode("\n", $output))), 'advisory');
    return FALSE;
  }
  // The shim prints exactly one line: CONFIRM=<token>
  $confirm = '';
  foreach ($output as $line) {
    if (strpos($line, 'CONFIRM=') === 0) {
      $confirm = substr($line, 8);
    }
  }
  if ($confirm === '') {
    drush_log(dt('Token shim returned no confirmation code: !out', array('!out' => implode("\n", $output))), 'advisory');
    return FALSE;
  }
  return 'https://' . d()->uri . '/' . PROVISION_TXP_ADMIN_PATH . '/index.php?lang=en-gb&confirm=' . rawurlencode($confirm);
}

/**
 * Compose + best-effort send the welcome mail (box-level MTA/relay
 * only; on boxes without a relay this logs and moves on). Content:
 * site URL, admin URL, username and a password-SET link —
 * never a plaintext password.
 */
function _provision_txp_send_welcome_mail($client_email, $login_link) {
  if (!$client_email || !filter_var($client_email, FILTER_VALIDATE_EMAIL)) {
    drush_log(dt('No valid client email; welcome mail skipped.'), 'notice');
    return;
  }
  // Header-injection hygiene: every value that reaches a header line is
  // CR/LF-stripped, not just the (already FILTER_VALIDATE_EMAIL'd) recipient.
  $uri = str_replace(array("\r", "\n"), '', d()->uri);
  $host = str_replace(array("\r", "\n"), '', php_uname('n'));
  $subject = '[' . $uri . '] ' . dt('Your new Textpattern site');
  $body = dt("Your new Textpattern site is ready.") . "\n\n"
    . dt("Site: ") . 'https://' . $uri . '/' . "\n"
    . dt("Admin: ") . 'https://' . $uri . '/' . PROVISION_TXP_ADMIN_PATH . '/' . "\n"
    . dt("Username: ") . 'admin' . "\n\n"
    . dt("Set your password here (the link expires):") . "\n"
    . $login_link . "\n";
  $headers = 'From: noreply@' . $host;
  if (@mail($client_email, $subject, $body, $headers)) {
    // The recipient stays out of the task log: it is the client's address.
    drush_log(dt('Welcome mail sent for !uri.', array('!uri' => $uri)), 'ok');
  }
  else {
    drush_log(dt('Welcome mail could not be sent (no MTA/relay on this box?) — the login link is recorded on the task instead.'), 'notice');
  }
}
