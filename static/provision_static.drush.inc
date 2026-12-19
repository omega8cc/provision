<?php
/**
 * @file
 * Static copies of retiring sites for the provisioning framework.
 *
 * A static copy is the pages a visitor without a login gets from a Drupal or
 * Backdrop site, fetched through the box's own vhost and kept as files: a
 * site with no PHP and no database, served by nginx alone. It lives on a
 * "Static copies" platform (a directory holding boa-static-copies.info and
 * no index.php, provision_platform_is_static()), one directory per copy:
 *
 *   sites/<name>/html/       the docroot, served with disable_symlinks on
 *   sites/<name>/html.next/  a run's staging folder, swapped in when complete
 *   sites/<name>/pages/      the archive page and the site's own 404 page
 *   sites/<name>/record/     never served, 0700: meta.ini, the report, the
 *                            index of a complete run (copy/), a run's state
 *                            (state/), and after the cutover the last backup
 *                            of the original site
 *   sites/<name>/drushrc.php the site options Provision writes
 *
 * Three commands, the Grav shape:
 *   provision-static-copy    on the source site: make or refresh the copy at a
 *                            temporary name on the static platform;
 *   provision-static-cutover on the copy: check it again, take the last
 *                            backup of the source, delete the source through
 *                            the panel's own Delete, then rename the copy to
 *                            the source's name through a static_rename task;
 *   provision-static-rename  on the copy: the rename leg (no backup).
 *
 * The usual site commands (verify, backup, delete, disable, enable, import)
 * have a static branch in the hook files beside this one; the others refuse
 * a static site. Every hook returns early unless the context root is a static
 * platform, and the Drupal layer's hooks return early on the foreign-CMS
 * union, so both command files fire for every command and the guards keep
 * them apart.
 *
 * Every static fact (the source, the runs, the check, the carry-over) lives
 * in record/meta.ini. The site's alias holds only the properties every site
 * has, so nothing that reads alias files learns a new line.
 *
 * The alias checks of a new name are the Grav layer's
 * (_provision_grav_check_new_name_alias() and its kin): the same rules for
 * the same files, shipped in the same tree.
 *
 * PHP 5.6 floor: this file and everything it includes.
 */

// Templates render via eval(), where __FILE__ no longer points here.
if (!defined('PROVISION_STATIC_DIR')) {
  define('PROVISION_STATIC_DIR', dirname(__FILE__));
}

/**
 * Implements hook_drush_init().
 */
function provision_static_drush_init() {
  provision_static_provision_register_autoload();
}

/**
 * Implements hook_drush_command().
 */
function provision_static_drush_command() {
  $items = array();
  $items['provision-static-copy'] = array(
    'description' => 'Make or refresh a static copy of this site: the pages a visitor without a login gets, fetched through the box\'s own vhost and kept as files at a temporary name on a static copies platform. The site itself is not changed.',
    'arguments' => array(
      '@new_site' => dt('The Drush alias of the copy (a new, unused name, or the name of this site\'s existing copy to refresh it).'),
      '@platform_name' => dt('The Drush alias of the static copies platform.'),
    ),
    'options' => array(
      'new_db_server' => dt('The no-database server the copy is attached to. Default: the account\'s server whose database service is "none".'),
      'static_source_nid' => dt('The panel\'s node id of this site, kept in the copy\'s record.'),
      'static_fresh' => dt('Start a refresh over instead of going on from an incomplete run.'),
      'static_depth' => dt('Rounds of links followed (default 15).'),
      'static_max_items' => dt('Addresses taken in all (default 200000).'),
      'static_max_seconds' => dt('Seconds one run may take (default 7200).'),
      'static_max_file_mb' => dt('The largest file kept, in MB (default 400); a larger one is left out and named in the report.'),
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @example.com provision-static-copy @static.example.com @platform_static' => 'Make a static copy of example.com at static.example.com.',
    ),
    // Drush's own level: at the root level Drush 8 includes the site's
    // bootstrap.inc, or its Composer autoloader, to learn the core's
    // version. The copy needs the site's record and nothing of its code.
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH,
  );
  $items['provision-static-cutover'] = array(
    'description' => 'Replace a site with its static copy: check the copy again, take the last backup of the site into the copy\'s record, delete the site through the panel\'s Delete task, then rename the copy to the site\'s name. Runs on the copy.',
    'arguments' => array(
      'target_domain' => dt('The name of the site the copy replaces.'),
    ),
    'options' => array(
      'cutover_source' => dt('The context name of the site the copy replaces; omitted when the name is free (a re-run after the Delete).'),
      'cutover_source_nid' => dt('The panel\'s node id of that site, checked against the copy\'s record.'),
      'static_cutover_checked' => dt('Set by the panel once its form checked the user\'s right to delete the site; refused without it.'),
      'static_confirm' => dt('The site\'s name as typed in the dialog; must equal the target.'),
      'static_accept' => dt('A comma list of the check\'s failed points the dialog\'s confirmation names: p2, p3, p4, stale, alias:<name>.'),
    ),
    'allow-additional-options' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
  );
  $items['provision-static-rename'] = array(
    'description' => 'Rename a static copy to the name of the site it was made from, with that site\'s aliases, redirection and basic authentication. Runs on the copy; the cutover calls it through the panel.',
    'arguments' => array(
      '@new_site' => dt('The Drush alias of the new name.'),
    ),
    'allow-additional-options' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
  );
  return $items;
}

/**
 * Implements hook_bootstrap_candidates().
 */
function provision_static_bootstrap_candidates() {
  require_once dirname(__FILE__) . '/Provision/StaticBoot.php';
  return array('Provision_StaticBoot');
}

/**
 * Register our directory as a place to find provision classes.
 */
function provision_static_provision_register_autoload() {
  static $loaded = FALSE;
  if (!$loaded) {
    $loaded = TRUE;
    provision_autoload_register_prefix('Provision_', dirname(__FILE__));
  }
}

/**
 * Implements hook_drush_help().
 */
function provision_static_drush_help($section) {
  switch ($section) {
    case 'error:PROVISION_STATIC_COPY_REFUSED':
      return dt('This site cannot have a static copy made.');
    case 'error:PROVISION_STATIC_COPY_FAILED':
      return dt('The static copy could not be made.');
    case 'error:PROVISION_STATIC_CUTOVER_REFUSED':
      return dt('The copy cannot replace the site yet.');
    case 'error:PROVISION_STATIC_CUTOVER_FAILED':
      return dt('Replacing the site with its static copy did not complete.');
    case 'error:PROVISION_STATIC_RENAME_FAILED':
      return dt('Could not rename the static copy.');
    case 'error:PROVISION_STATIC_UNSUPPORTED':
      return dt('This task is not available for a static copy.');
  }
}

/**
 * Implements hook_provision_config_load_templates().
 *
 * The static vhost for a static site's own vhost configs only (exact class,
 * as the Grav hook does), and only while the site is enabled: a disabled
 * site renders the stock disabled vhost.
 */
function provision_static_provision_config_load_templates($config) {
  if (!is_object($config)) {
    return array();
  }
  // Class first: Provision_Config proxies unknown properties to the context.
  $class = get_class($config);
  if ($class !== 'Provision_Config_Nginx_Site' && $class !== 'Provision_Config_Nginx_Ssl_Site') {
    return array();
  }
  $root = $config->root;
  if (!is_string($root) || $root === '' || !provision_platform_is_static($root)) {
    return array();
  }
  $why = _provision_static_platform_why($root);
  if ($why !== '') {
    drush_set_error('PROVISION_STATIC_UNTRUSTED', dt('No vhost is written for a static copy on @root: @why.', array('@root' => $root, '@why' => $why)));
    return array();
  }
  if (!$config->site_enabled) {
    return array();
  }
  $base = dirname(__FILE__) . '/templates';
  if ($class === 'Provision_Config_Nginx_Site') {
    return array($base . '/vhost_static.tpl.php');
  }
  return array($base . '/vhost_ssl_static.tpl.php');
}

/**
 * Load the fetch, the reader and the check.
 */
function _provision_static_load_engine() {
  require_once dirname(__FILE__) . '/static/check.inc';
}

/**
 * The record folder of a copy.
 */
function _provision_static_record($site_path) {
  return $site_path . '/record';
}

/**
 * The task's effective user id, or -1 when PHP cannot tell it.
 */
function _provision_static_euid() {
  return function_exists('posix_geteuid') ? (int) posix_geteuid() : -1;
}

/**
 * Why a folder or a file is not the task's own to write into, or ''.
 *
 * It must be of the kind asked, no link, owned by the task's effective user
 * and not writable by group or other: an account's shell logins share its
 * system user's group, so a group write bit is a login's write.
 *
 * @param string $path
 *   The path, never followed.
 * @param string $kind
 *   'dir' or 'file'.
 * @param bool $check_mode
 *   FALSE to leave the write bits out (the static Verify sets them).
 */
function _provision_static_own_why($path, $kind, $check_mode = TRUE) {
  clearstatcache();
  $st = @lstat($path);
  if ($st === FALSE) {
    return dt('@path is missing', array('@path' => $path));
  }
  $type = $st['mode'] & 0170000;
  if ($type === 0120000) {
    return dt('@path is a link', array('@path' => $path));
  }
  if ($kind === 'dir' && $type !== 0040000) {
    return dt('@path is not a folder', array('@path' => $path));
  }
  if ($kind === 'file' && $type !== 0100000) {
    return dt('@path is not a regular file', array('@path' => $path));
  }
  $uid = _provision_static_euid();
  if ($uid < 0) {
    return dt('the task cannot tell its own user (PHP has no posix functions)');
  }
  if ((int) $st['uid'] !== $uid) {
    return dt('@path belongs to user @owner, not to the task\'s user @uid', array('@path' => $path, '@owner' => $st['uid'], '@uid' => $uid));
  }
  if ($check_mode && ($st['mode'] & 0022)) {
    return dt('@path can be written by group or other (mode @mode)', array('@path' => $path, '@mode' => sprintf('%04o', $st['mode'] & 07777)));
  }
  return '';
}

/**
 * Why a folder is not a trusted static copies platform, or ''.
 *
 * The marker file says what a folder is for; it does not make the folder
 * safe to write into. A platform is trusted by its path: its root is its own
 * real path (no link on the way), the root, the marker and sites/ belong to
 * the task's user, none is a link and none can be written by group or other,
 * and every folder above the root belongs to that user or to root and cannot
 * be written by group or other. sites/all, sites/all/drush and the platform's
 * drushrc.php, which Drush loads, are held to the same when they exist.
 *
 * @param string $root
 *   The platform's root.
 * @param bool $verify
 *   TRUE for the static Verify of the platform: sites/ may be missing,
 *   which it makes.
 * @param bool $modes
 *   FALSE for the static Verify before it sets the modes of the root and of
 *   the folders under it: their write bits are left out.
 */
function _provision_static_platform_why($root, $verify = FALSE, $modes = TRUE) {
  $root = (string) $root;
  if ($root === '' || $root[0] !== '/' || $root === '/') {
    return dt('@root is not a platform root', array('@root' => $root));
  }
  $root = rtrim($root, '/');
  $uid = _provision_static_euid();
  if ($uid < 0) {
    return dt('the task cannot tell its own user (PHP has no posix functions)');
  }
  clearstatcache();
  $real = realpath($root);
  if ($real === FALSE || $real !== $root) {
    return dt('@root is not its own real path (a link on its way, or no folder)', array('@root' => $root));
  }
  for ($dir = dirname($root); TRUE; $dir = dirname($dir)) {
    $st = @lstat($dir);
    if ($st === FALSE || ($st['mode'] & 0170000) !== 0040000) {
      return dt('@path, above the platform, is not a folder', array('@path' => $dir));
    }
    if ((int) $st['uid'] !== 0 && (int) $st['uid'] !== $uid) {
      return dt('@path, above the platform, belongs to user @owner', array('@path' => $dir, '@owner' => $st['uid']));
    }
    if ($st['mode'] & 0022) {
      return dt('@path, above the platform, can be written by group or other (mode @mode)', array('@path' => $dir, '@mode' => sprintf('%04o', $st['mode'] & 07777)));
    }
    if ($dir === '/') {
      break;
    }
  }
  $why = _provision_static_own_why($root, 'dir', $modes);
  if ($why === '') {
    $why = _provision_static_own_why($root . '/boa-static-copies.info', 'file');
  }
  if ($why === '' && !($verify && !file_exists($root . '/sites') && !is_link($root . '/sites'))) {
    $why = _provision_static_own_why($root . '/sites', 'dir', $modes);
  }
  foreach (array('/sites/all' => 'dir', '/sites/all/drush' => 'dir', '/sites/all/drush/drushrc.php' => 'file') as $sub => $kind) {
    if ($why === '' && (file_exists($root . $sub) || is_link($root . $sub))) {
      $why = _provision_static_own_why($root . $sub, $kind, $modes || $kind === 'file');
    }
  }
  return $why;
}

/**
 * Why a copy's own folders are not the task's own, or ''.
 *
 * The copy folder is sites/<name> of its platform, and it and every folder of
 * the copy that exists (html, pages, record, html.next, html.old, the run's
 * state and index, the scratch folders of the live asks) and its
 * drushrc.php pass _provision_static_own_why(). With the platform proven, a
 * login cannot put anything in their place after this check. '' as well when
 * the copy folder does not exist at all: there is nothing to write into.
 */
function _provision_static_chain_why($site_path, $root) {
  $site_path = rtrim((string) $site_path, '/');
  $name = basename($site_path);
  if (dirname($site_path) !== rtrim((string) $root, '/') . '/sites' || $name === '' || $name[0] === '.' || $name === 'all') {
    return dt('@path is not a copy folder of the platform @root', array('@path' => $site_path, '@root' => $root));
  }
  if (!file_exists($site_path) && !is_link($site_path)) {
    return '';
  }
  $dirs = array('', '/html', '/pages', '/record', '/html.next', '/html.old', '/record/state', '/record/copy');
  $asks = glob($site_path . '/record/ask-*');
  foreach (is_array($asks) ? $asks : array() as $ask) {
    $dirs[] = substr($ask, strlen($site_path));
  }
  foreach ($dirs as $sub) {
    $path = $site_path . $sub;
    if ($sub !== '' && !file_exists($path) && !is_link($path)) {
      continue;
    }
    $why = _provision_static_own_why($path, 'dir');
    if ($why !== '') {
      return $why;
    }
  }
  if (file_exists($site_path . '/drushrc.php') || is_link($site_path . '/drushrc.php')) {
    return _provision_static_own_why($site_path . '/drushrc.php', 'file');
  }
  return '';
}

/**
 * Refuse a static task on a platform or a copy that is not proven.
 *
 * TRUE when the context is no static copies platform or copy, or is a proven
 * one (_provision_static_platform_why(), and for a copy
 * _provision_static_chain_why()); otherwise the error is set. Every static
 * task calls it before it writes anything.
 */
function _provision_static_guard($context = NULL) {
  if (is_null($context)) {
    $context = d();
  }
  if (!provision_platform_is_static($context)) {
    return TRUE;
  }
  $why = _provision_static_platform_why($context->root);
  if ($why === '' && $context->type === 'site') {
    $why = _provision_static_chain_why($context->site_path, $context->root);
  }
  if ($why !== '') {
    return drush_set_error('PROVISION_STATIC_UNTRUSTED', dt('Refused: @why. A static copies platform and its copies must belong to the system user, with no link and no write by group or other on them or on any folder above the platform.', array('@why' => $why)));
  }
  if ($context->type === 'site' && !_provision_static_task_lock($context->site_path)) {
    return drush_set_error('PROVISION_STATIC_BUSY', dt('Refused: another task of this copy is running.'));
  }
  return TRUE;
}

/**
 * Hold the copy's task lock (record/task.lock) until this process ends: one
 * task of a copy at a time, the lock never waited for. The holder writes its
 * process id into the file and into its environment, so a task it starts
 * itself (the Verify after a copy or a rename, the rename the cutover runs)
 * passes on the lock its parent holds; a task the panel started apart does
 * not.
 *
 * @return bool
 *   TRUE when this process or its parent holds the lock, or the copy has no
 *   record folder yet; FALSE when another task of the copy holds it.
 */
function _provision_static_task_lock($site_path) {
  static $held = array();
  $record = _provision_static_record($site_path);
  if (!is_dir($record) || is_link($record)) {
    return TRUE;
  }
  $file = $record . '/task.lock';
  if (isset($held[$file])) {
    return TRUE;
  }
  if (is_link($file)) {
    return FALSE;
  }
  $old = umask(077);
  $h = @fopen($file, 'c+');
  umask($old);
  if ($h === FALSE) {
    return FALSE;
  }
  if (flock($h, LOCK_EX | LOCK_NB)) {
    ftruncate($h, 0);
    rewind($h);
    fwrite($h, getmypid() . "\n");
    fflush($h);
    $held[$file] = $h;
    putenv('PROVISION_STATIC_TASK_LOCK=' . getmypid());
    return TRUE;
  }
  $holder = trim((string) fgets($h, 32));
  fclose($h);
  return $holder !== '' && preg_match('/^[1-9][0-9]{0,9}$/D', $holder) && getenv('PROVISION_STATIC_TASK_LOCK') === $holder;
}

/**
 * Text the site chose (a page's title, a form id, an address, a database
 * message), as the task keeps it: no control character, at most 200
 * characters.
 */
function _provision_static_site_text($value) {
  _provision_static_load_engine();
  return provision_static_text_cut($value, 200);
}

/**
 * Text for the panel's task log: <, > and & escaped, once. The panel prints a
 * task message as markup and keeps links in it, so the site's text goes in
 * escaped by the task, through a ! placeholder that no core escapes again.
 */
function _provision_static_html($text) {
  return htmlspecialchars((string) $text, ENT_NOQUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

/**
 * Read a copy's record/meta.ini; array() when there is none.
 */
function _provision_static_meta_read($site_path) {
  $file = _provision_static_record($site_path) . '/meta.ini';
  if (!is_file($file) || is_link($file)) {
    return array();
  }
  $meta = @parse_ini_file($file, FALSE, INI_SCANNER_RAW);
  return is_array($meta) ? $meta : array();
}

/**
 * Write a copy's record/meta.ini: $changes merged over what is there.
 */
function _provision_static_meta_write($site_path, $changes) {
  $record = _provision_static_record($site_path);
  // Never made here: a copy whose record is gone is not written again.
  if (!is_dir($record) || is_link($record)) {
    return FALSE;
  }
  $meta = array_merge(_provision_static_meta_read($site_path), $changes);
  ksort($meta);
  $body = "; The record of a static copy, written by its tasks.\n";
  foreach ($meta as $key => $value) {
    if (!preg_match('/^[a-z0-9_]+$/D', $key)) {
      continue;
    }
    $body .= $key . ' = "' . str_replace(array('"', "\n", "\r"), '', (string) $value) . "\"\n";
  }
  $tmp = $record . '/meta.ini.tmp';
  if (@file_put_contents($tmp, $body) === FALSE) {
    return FALSE;
  }
  @chmod($tmp, 0600);
  return @rename($tmp, $record . '/meta.ini');
}

/**
 * What a cutover carries from the site to its copy, kept in
 * record/carry.json (0600): the aliases, the redirection target, the
 * encryption setting, the HTTP basic authentication. JSON, since a password
 * may hold any character.
 */
function _provision_static_carry_write($site_path, $record) {
  $carry = array(
    'aliases' => array(),
    'redirection' => '',
    'ssl_enabled' => 0,
    'auth' => array(),
  );
  foreach ((array) (isset($record['aliases']) ? $record['aliases'] : array()) as $alias) {
    $alias = strtolower(trim((string) $alias));
    if ($alias !== '' && preg_match('#^[a-z0-9][a-z0-9./-]*$#D', $alias)) {
      $carry['aliases'][] = $alias;
    }
  }
  if (!empty($record['redirection']) && is_string($record['redirection'])) {
    $carry['redirection'] = _provision_static_host_name(strtolower($record['redirection']));
  }
  if (!empty($record['ssl_enabled'])) {
    $carry['ssl_enabled'] = (int) $record['ssl_enabled'];
  }
  foreach (array('http_basic_auth_username', 'http_basic_auth_password', 'http_basic_auth_message', 'http_basic_auth_whitelist') as $key) {
    if (isset($record[$key]) && is_string($record[$key]) && $record[$key] !== '') {
      $carry['auth'][$key] = $record[$key];
    }
  }
  // A value json_encode() cannot take (a basic authentication value that is
  // not UTF-8) refuses the cutover: an empty file would drop the site's
  // names at the rename without a word.
  $json = json_encode($carry);
  if (!is_string($json) || $json === '') {
    return FALSE;
  }
  $file = _provision_static_record($site_path) . '/carry.json';
  $old = umask(077);
  $ok = @file_put_contents($file . '.tmp', $json) !== FALSE && @chmod($file . '.tmp', 0600) && @rename($file . '.tmp', $file);
  umask($old);
  return $ok ? $carry : FALSE;
}

/**
 * A host name and nothing else, lower case, or ''.
 */
function _provision_static_host_name($name) {
  $name = (string) $name;
  return preg_match('/^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?)+$/D', $name) ? $name : '';
}

/**
 * Write record/carry.json again when a replacement that stopped left one.
 *
 * The rename reads it once the site is gone, so after each run of the copy it
 * says what the site has now, not what it had when the replacement stopped.
 */
function _provision_static_carry_refresh($site_path, $record) {
  if (!is_file(_provision_static_record($site_path) . '/carry.json')) {
    return TRUE;
  }
  return !empty($record) && _provision_static_carry_write($site_path, $record) !== FALSE;
}

/**
 * Read record/carry.json; the empty carry when there is none, with 'known'
 * telling one from a site that had nothing to carry.
 */
function _provision_static_carry_read($site_path) {
  $carry = array('aliases' => array(), 'redirection' => '', 'ssl_enabled' => 0, 'auth' => array());
  $known = FALSE;
  $file = _provision_static_record($site_path) . '/carry.json';
  if (is_file($file) && !is_link($file)) {
    $read = json_decode((string) @file_get_contents($file), TRUE);
    if (is_array($read)) {
      $known = isset($read['auth']) && is_array($read['auth']);
      foreach ($carry as $key => $default) {
        if (isset($read[$key]) && gettype($read[$key]) === gettype($default)) {
          $carry[$key] = $read[$key];
        }
      }
    }
  }
  $carry['redirection'] = _provision_static_host_name($carry['redirection']);
  $carry['known'] = $known;
  return $carry;
}

/**
 * The options of a copy's context with the password of the site it replaces,
 * or with none when the site had none.
 *
 * A password the copy alone had was for its temporary name. It stays when
 * nothing is written down, for nothing says then that the site was open.
 */
function _provision_static_carry_auth($options, $carry) {
  if ($carry['known']) {
    foreach (array('http_basic_auth_username', 'http_basic_auth_password', 'http_basic_auth_message', 'http_basic_auth_whitelist') as $key) {
      unset($options[$key]);
    }
  }
  foreach ($carry['auth'] as $key => $value) {
    $options[$key] = $value;
  }
  return $options;
}

/**
 * Make the folders of a copy with their modes.
 */
function _provision_static_make_dirs($site_path) {
  _provision_static_load_engine();
  $old = umask(022);
  $ok = TRUE;
  foreach (array('' => 0755, '/html' => 0755, '/pages' => 0755, '/record' => 0700) as $dir => $mode) {
    $ok = provision_static_mkdir($site_path . $dir, $mode) && $ok;
  }
  umask($old);
  return $ok;
}

/**
 * Whether a server alias file is that of a server with no database service.
 * The file is read, never loaded.
 */
function _provision_static_is_none_server($file) {
  if (!is_file($file) || is_link($file)) {
    return FALSE;
  }
  $text = @file_get_contents($file, FALSE, NULL, 0, 1048576);
  if (!is_string($text)) {
    return FALSE;
  }
  // The panel writes no service type it holds as none, so its no-database
  // server (hosting_grav's, named none.<panel host>) has no db_service_type
  // line at all.
  $typed_none = preg_match('/[\'"]db_service_type[\'"]\s*=>\s*[\'"](?:none|NONE)[\'"]/', $text);
  $untyped = !preg_match('/[\'"](?:db|http)_service_type[\'"]\s*=>/', $text)
    && preg_match('/[\'"]remote_host[\'"]\s*=>\s*[\'"]none\./', $text);
  return $typed_none || $untyped;
}

/**
 * The no-database server a copy attaches to.
 *
 * The --new_db_server option, else the account's server whose database
 * service is "none" (the one hosting_grav makes): its alias file is read,
 * never loaded as a context. '' when there is none.
 */
function _provision_static_none_db_server() {
  $home = drush_server_home() . '/.drush/';
  $named = drush_get_option('new_db_server', '');
  if (is_string($named) && $named !== '') {
    // A server named on the command line is held to the same test as the
    // one found: a copy is never attached to a database server.
    $named = ltrim($named, '@');
    if (!preg_match('/^server_[a-z0-9_.-]+$/D', $named) || !_provision_static_is_none_server($home . $named . '.alias.drushrc.php')) {
      return '';
    }
    return '@' . $named;
  }
  $files = glob($home . 'server_*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    if (_provision_static_is_none_server($file)) {
      return '@' . basename($file, '.alias.drushrc.php');
    }
  }
  return '';
}

/**
 * The database settings a site's drushrc.php records, read as text.
 */
function _provision_static_drushrc_creds($site_path) {
  $creds = array();
  $file = $site_path . '/drushrc.php';
  if (!is_file($file) || !is_readable($file)) {
    return $creds;
  }
  $body = _provision_static_read_small($file);
  if (!is_string($body)) {
    return $creds;
  }
  foreach (array('db_type', 'db_user', 'db_passwd', 'db_host', 'db_name', 'db_port') as $key) {
    if (preg_match('/\$options\s*\[\s*[\'"]' . $key . '[\'"]\s*\]\s*=\s*[\'"]([^\'"]*)[\'"]/', $body, $m)) {
      $creds[$key] = $m[1];
    }
  }
  return $creds;
}

/**
 * Connect to a site's database with its own credentials.
 *
 * @return PDO|string
 *   The connection, or the reason there is none.
 */
function _provision_static_db_connect($creds) {
  foreach (array('db_name', 'db_user', 'db_passwd', 'db_host') as $key) {
    if (!isset($creds[$key]) || $creds[$key] === '') {
      return dt('the site\'s drushrc.php records no @key', array('@key' => $key));
    }
  }
  if (!class_exists('PDO')) {
    return dt('PHP has no PDO');
  }
  $port = !empty($creds['db_port']) ? (int) $creds['db_port'] : 3306;
  $dsn = 'mysql:host=' . $creds['db_host'] . ';port=' . $port . ';dbname=' . $creds['db_name'];
  try {
    return new PDO($dsn, $creds['db_user'], $creds['db_passwd'], array(
      PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
      PDO::ATTR_TIMEOUT => 10,
    ));
  }
  catch (PDOException $e) {
    return $e->getMessage();
  }
}

/**
 * Whether a table, or a column of it, exists in the connected database.
 */
function _provision_static_db_has($db, $table, $column = '') {
  try {
    // A table, never a view of that name.
    if ($column === '') {
      $st = $db->prepare("SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = ? AND TABLE_TYPE = 'BASE TABLE'");
      $st->execute(array($table));
    }
    else {
      $st = $db->prepare("SELECT COUNT(*) FROM information_schema.COLUMNS c JOIN information_schema.TABLES t ON t.TABLE_SCHEMA = c.TABLE_SCHEMA AND t.TABLE_NAME = c.TABLE_NAME WHERE c.TABLE_SCHEMA = DATABASE() AND c.TABLE_NAME = ? AND c.COLUMN_NAME = ? AND t.TABLE_TYPE = 'BASE TABLE'");
      $st->execute(array($table, $column));
    }
    return (int) $st->fetchColumn() > 0;
  }
  catch (PDOException $e) {
    return FALSE;
  }
}

/**
 * Hold the session's next statements to the time left, where the server
 * takes a limit: MySQL and Percona by max_execution_time, MariaDB by
 * max_statement_time. A server that takes neither runs them unlimited.
 */
function _provision_static_db_time($db, $deadline) {
  $left = max(1, (int) $deadline - time());
  foreach (array('SET SESSION max_execution_time = ' . ($left * 1000), 'SET SESSION max_statement_time = ' . $left) as $sql) {
    try {
      $db->exec($sql);
      return;
    }
    catch (PDOException $e) {
    }
  }
}

/**
 * What the site's database says: its published nodes' addresses, its newest
 * content date, its redirects, its size.
 *
 * Fixed SELECT statements only, with the site's own credentials, each held
 * to the time left to $deadline where the server takes a limit, on tables
 * that are tables, never views. The core is told by its tables: Drupal 8+ by
 * node_field_data, Drupal 6 by url_alias.dst, Drupal 7 and Backdrop by the
 * node table. A node whose alias table is missing is read by its node path.
 * At most $max_items nodes are read; 'nodes_cut' says when there were more.
 *
 * @return array
 *   'error' ('' or why nothing was read), 'family', 'nodes' (addresses),
 *   'nodes_cut', 'newest' (a Unix time, 0 when unknown), 'redirects' (-1
 *   when there is no redirect table), 'bytes' (the database's size),
 *   'db_name'.
 */
function _provision_static_db_facts($site_path, $deadline = 0, $max_items = 0) {
  $facts = array('error' => '', 'family' => '', 'nodes' => array(), 'nodes_cut' => FALSE, 'newest' => 0, 'redirects' => -1, 'bytes' => 0, 'db_name' => '');
  $deadline = ($deadline > 0) ? (int) $deadline : time() + 600;
  $max_items = ($max_items > 0) ? (int) $max_items : 200000;
  $creds = _provision_static_drushrc_creds($site_path);
  $facts['db_name'] = isset($creds['db_name']) ? $creds['db_name'] : '';
  $db = _provision_static_db_connect($creds);
  if (!is_object($db)) {
    $facts['error'] = (string) $db;
    return $facts;
  }
  try {
    _provision_static_db_time($db, $deadline);
    if (_provision_static_db_has($db, 'node_field_data')) {
      $facts['family'] = 'd8';
      if (_provision_static_db_has($db, 'path_alias')) {
        $nodes = "SELECT n.nid, (SELECT a.alias FROM path_alias a WHERE a.path = CONCAT('/node/', n.nid) AND a.status = 1 ORDER BY a.id DESC LIMIT 1) FROM node_field_data n WHERE n.status = 1 AND n.default_langcode = 1";
      }
      elseif (_provision_static_db_has($db, 'url_alias')) {
        $nodes = "SELECT n.nid, (SELECT a.alias FROM url_alias a WHERE a.source = CONCAT('/node/', n.nid) ORDER BY a.pid DESC LIMIT 1) FROM node_field_data n WHERE n.status = 1 AND n.default_langcode = 1";
      }
      else {
        $nodes = "SELECT n.nid, NULL FROM node_field_data n WHERE n.status = 1 AND n.default_langcode = 1";
      }
      $newest = 'SELECT MAX(n.changed) FROM node_field_data n WHERE n.status = 1';
      $redirects = _provision_static_db_has($db, 'redirect') ? 'SELECT COUNT(*) FROM redirect' : '';
    }
    elseif (_provision_static_db_has($db, 'url_alias', 'dst') && _provision_static_db_has($db, 'node')) {
      $facts['family'] = 'd6';
      $nodes = "SELECT n.nid, (SELECT a.dst FROM url_alias a WHERE a.src = CONCAT('node/', n.nid) ORDER BY a.pid DESC LIMIT 1) FROM node n WHERE n.status = 1";
      $newest = 'SELECT MAX(n.changed) FROM node n WHERE n.status = 1';
      $redirects = _provision_static_db_has($db, 'path_redirect') ? 'SELECT COUNT(*) FROM path_redirect' : '';
    }
    elseif (_provision_static_db_has($db, 'node')) {
      // Backdrop keeps Drupal 7's node and url_alias columns; its url_alias
      // says langcode where Drupal 7's says language.
      $facts['family'] = _provision_static_db_has($db, 'url_alias', 'langcode') ? 'backdrop' : 'd7';
      if (_provision_static_db_has($db, 'url_alias')) {
        $nodes = "SELECT n.nid, (SELECT a.alias FROM url_alias a WHERE a.source = CONCAT('node/', n.nid) ORDER BY a.pid DESC LIMIT 1) FROM node n WHERE n.status = 1";
      }
      else {
        $nodes = "SELECT n.nid, NULL FROM node n WHERE n.status = 1";
      }
      $newest = 'SELECT MAX(n.changed) FROM node n WHERE n.status = 1';
      $redirects = _provision_static_db_has($db, 'redirect') ? 'SELECT COUNT(*) FROM redirect' : '';
    }
    else {
      $facts['error'] = dt('no node table (a table prefix is not read)');
      return $facts;
    }
    _provision_static_db_time($db, $deadline);
    $rows = $db->query($nodes . ' LIMIT ' . ($max_items + 1))->fetchAll(PDO::FETCH_NUM);
    if (count($rows) > $max_items) {
      $facts['nodes_cut'] = TRUE;
      $rows = array_slice($rows, 0, $max_items);
    }
    foreach ($rows as $row) {
      if ($row[1] !== NULL && $row[1] !== '') {
        $segs = explode('/', trim($row[1], '/'));
        $facts['nodes'][] = '/' . implode('/', array_map('rawurlencode', $segs));
      }
      else {
        $facts['nodes'][] = '/node/' . (int) $row[0];
      }
    }
    _provision_static_db_time($db, $deadline);
    $facts['newest'] = (int) $db->query($newest)->fetchColumn();
    if ($redirects !== '') {
      _provision_static_db_time($db, $deadline);
      $facts['redirects'] = (int) $db->query($redirects)->fetchColumn();
    }
    _provision_static_db_time($db, $deadline);
    $facts['bytes'] = (float) $db->query('SELECT COALESCE(SUM(DATA_LENGTH + INDEX_LENGTH), 0) FROM information_schema.TABLES WHERE TABLE_SCHEMA = DATABASE()')->fetchColumn();
  }
  catch (PDOException $e) {
    $facts['error'] = $e->getMessage();
  }
  return $facts;
}

/**
 * The door a fetch asks a site through.
 *
 * @param string $host
 *   The name asked for: a host name and nothing else, since it becomes
 *   curl's connect-to line and the name every address is checked against.
 * @param string $scheme
 *   http or https.
 * @param array $options
 *   The site's alias options, for its HTTP basic authentication.
 *
 * @return array|false
 *   FALSE for a name that is not a host name.
 */
function _provision_static_door($host, $scheme, $options) {
  $host = _provision_static_host_name(strtolower((string) $host));
  if ($host === '') {
    return FALSE;
  }
  $scheme = ($scheme === 'https') ? 'https' : 'http';
  $port = ($scheme === 'https') ? 443 : 80;
  $auth = '';
  if (!empty($options['http_basic_auth_username']) && !empty($options['http_basic_auth_password'])) {
    $auth = $options['http_basic_auth_username'] . ':' . $options['http_basic_auth_password'];
  }
  return array(
    'host' => $host,
    'scheme' => $scheme,
    'connect' => $host . ':' . $port . ':127.0.0.1:' . $port,
    'auth' => $auth,
  );
}

/**
 * The limits of one live ask (provision_static_ask()): the largest answer,
 * the deadline, the margin of the disk that holds $path.
 */
function _provision_static_ask_limits($max_file, $deadline, $path) {
  return array(
    'max_file' => $max_file,
    'deadline' => $deadline,
    'margin' => provision_static_margin($path, provision_static_bounds(d()->uri)),
  );
}

/**
 * The name and scheme visitors reach a site at.
 *
 * The redirection target when the site redirects its names to one, else its
 * name; https when the site has its own certificate, or when its http vhost
 * sends a visitor of / to https at the same name, as a site behind the box's
 * wildcard front can.
 */
function _provision_static_live_door($context, $scratch, $deadline) {
  _provision_static_load_engine();
  $options = $context->options;
  $host = $context->uri;
  if (!empty($context->redirection) && is_string($context->redirection) && $context->redirection !== $context->uri) {
    $host = $context->redirection;
  }
  $scheme = (!empty($context->ssl_enabled) && (int) $context->ssl_enabled >= 1) ? 'https' : 'http';
  $door = _provision_static_door($host, 'http', $options);
  if ($door === FALSE) {
    return FALSE;
  }
  if ($scheme === 'http') {
    $rows = provision_static_ask($door, array('/'), $scratch, _provision_static_ask_limits(PROVISION_STATIC_ASK_PAGE, $deadline, dirname($scratch)));
    provision_static_rmtree($scratch);
    if (isset($rows[0]) && $rows[0][5] === 0 && $rows[0][0] >= 300 && $rows[0][0] < 400
      && stripos($rows[0][3], 'https://' . $door['host'] . '/') === 0) {
      $scheme = 'https';
    }
  }
  return _provision_static_door($host, $scheme, $options);
}

/**
 * The aliases of a site that serve its pages under their own name (none
 * when the site redirects them), without dev and nodns names and without
 * the subdirectory addresses.
 */
function _provision_static_serving_aliases($context) {
  $out = array();
  if (!empty($context->redirection)) {
    return $out;
  }
  foreach ((array) $context->aliases as $alias) {
    $alias = strtolower(trim((string) $alias));
    // A host name and nothing else: it becomes part of a file name in the
    // docroot and of curl's connect-to line.
    if (_provision_static_host_name($alias) === ''
      || preg_match('/\.(?:nodns|dev|devel)\./', $alias)) {
      continue;
    }
    $out[] = $alias;
  }
  return array_values(array_unique($out));
}

/**
 * Whether a site hosts sites at subdirectory addresses of its name.
 */
function _provision_static_hosts_subdirs($uri) {
  $subdird = d('@server_master')->http_subdird_path;
  if (!is_string($subdird) || $subdird === '') {
    return FALSE;
  }
  $confs = glob($subdird . '/' . $uri . '/*.conf');
  return is_array($confs) && count($confs) > 0;
}

/**
 * Whether a site keeps everything below /user for listed addresses: there is
 * a file its own vhost takes in by the same name.
 */
function _provision_static_user_list($uri) {
  $includes = d('@server_master')->include_path;
  if (!is_string($includes) || $includes === '' || _provision_static_host_name(strtolower($uri)) === '') {
    return FALSE;
  }
  $confs = glob($includes . '/user_admin_access/' . $uri . '.conf*');
  return is_array($confs) && count($confs) > 0;
}

/**
 * The starting points of a run.
 */
function _provision_static_seeds($nodes) {
  $seeds = array(array('/', 'front'));
  foreach (array('/robots.txt', '/llms.txt', '/llms-full.txt', '/favicon.ico', '/sitemap.xml', '/rss.xml', '/ads.txt', '/.well-known/security.txt') as $fixed) {
    $seeds[] = array($fixed, 'well-known');
  }
  foreach ($nodes as $address) {
    $seeds[] = array($address, 'node');
  }
  return $seeds;
}

/**
 * The archive page: what a form, a search or any write answers with.
 */
function _provision_static_archive_page($site_name, $date) {
  $name = htmlspecialchars($site_name, ENT_QUOTES, 'UTF-8');
  $day = htmlspecialchars($date, ENT_QUOTES, 'UTF-8');
  return "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
    . "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
    . "<meta name=\"robots\" content=\"noindex\">\n"
    . "<title>This site is an archive</title>\n"
    . "<style>body{font:1.05rem/1.5 system-ui,sans-serif;max-width:36rem;margin:4rem auto;padding:0 1rem;color:#222}a{color:#05c}</style>\n"
    . "</head>\n<body>\n<h1>This site is an archive</h1>\n"
    . "<p>" . $name . " is kept as it was on " . $day . ". Its pages can be read, but searching, logging in and sending forms are no longer possible.</p>\n"
    . "<p><a href=\"/\">Go to the front page</a></p>\n</body>\n</html>\n";
}

/**
 * The plain "not found" page, for a site whose own could not be fetched.
 */
function _provision_static_plain_404() {
  return "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"robots\" content=\"noindex\">\n"
    . "<title>Page not found</title>\n</head>\n<body>\n<h1>Page not found</h1>\n"
    . "<p>The page you asked for is not in this archive.</p>\n<p><a href=\"/\">Go to the front page</a></p>\n</body>\n</html>\n";
}

/**
 * Write the two pages of the copy's own: the archive page and the site's
 * "not found" page, asked of the live site once.
 *
 * @return array
 *   array(written, whether the site's own 404 page was fetched).
 */
function _provision_static_write_pages($site_path, $live, $site_name, $deadline) {
  $pages = $site_path . '/pages';
  if (!is_dir($pages) || is_link($pages)) {
    return array(FALSE, FALSE);
  }
  $scratch = _provision_static_record($site_path) . '/ask-404';
  $probe = '/__boa-static-copy-not-found-' . substr(md5(uniqid('', TRUE)), 0, 12);
  $rows = provision_static_ask($live, array($probe), $scratch, _provision_static_ask_limits(PROVISION_STATIC_ASK_SMALL, $deadline, dirname($scratch)));
  $body = '';
  // The body is the task's own answer file under the scratch folder
  // (provision_static_ask()), never a path the answer names, and whole.
  if (isset($rows[0]) && $rows[0][5] === 0 && $rows[0][0] === 404 && $rows[0][1] === 'text/html' && is_file($rows[0][2]) && !is_link($rows[0][2])) {
    $body = (string) @file_get_contents($rows[0][2], FALSE, NULL, 0, 1048576);
  }
  provision_static_rmtree($scratch);
  $own = ($body !== '');
  if (!$own) {
    $body = _provision_static_plain_404();
  }
  $old = umask(022);
  $ok = @file_put_contents($pages . '/404.html', $body) !== FALSE && @chmod($pages . '/404.html', 0644);
  $ok = @file_put_contents($pages . '/archive.html', _provision_static_archive_page($site_name, date('Y-m-d'))) !== FALSE && @chmod($pages . '/archive.html', 0644) && $ok;
  umask($old);
  return array($ok, $own);
}

/**
 * The language of an HTML file, from <html lang>, or ''.
 */
function _provision_static_lang_of($file) {
  $head = @file_get_contents($file, FALSE, NULL, 0, 65536);
  if (is_string($head) && preg_match('/<html[^>]*\slang\s*=\s*["\']?([A-Za-z0-9-]+)/i', $head, $m)) {
    return strtolower($m[1]);
  }
  return '';
}

/**
 * Ask each serving alias for its front page and its robots and llms files.
 *
 * A file that differs from the main name's is kept as <alias>.<file> in the
 * docroot, which the vhost serves at that alias once the copy has the site's
 * name.
 *
 * The asks hold to $deadline: each alias is read while there is time, its
 * front page first. A front page larger than PROVISION_STATIC_ASK_PAGE is
 * compared by status and type only; a robots or llms file larger than
 * PROVISION_STATIC_ASK_SMALL is not kept.
 *
 * @return array
 *   Alias => 'same' or 'differ', by the front page's status, type, title and
 *   language at the alias against the main name's; 'not-judged' for an
 *   alias there was no time or room to ask.
 */
function _provision_static_alias_reads($site_path, $live, $aliases, $docroot, $deadline) {
  $result = array();
  if (empty($aliases)) {
    return $result;
  }
  $scratch = _provision_static_record($site_path) . '/ask-alias';
  if (!provision_static_mkdir($scratch, 0700)) {
    return $result;
  }
  $page = _provision_static_ask_limits(PROVISION_STATIC_ASK_PAGE, $deadline, $scratch);
  $small = _provision_static_ask_limits(PROVISION_STATIC_ASK_SMALL, $deadline, $scratch);
  $main = provision_static_ask($live, array('/'), $scratch . '/main', $page);
  $whole = isset($main[0]) && $main[0][5] === 0;
  $main_title = $whole ? provision_static_title_of($main[0][2]) : '';
  $main_lang = $whole ? _provision_static_lang_of($main[0][2]) : '';
  $old = umask(022);
  foreach ($aliases as $alias) {
    $door = _provision_static_door($alias, $live['scheme'], array());
    if ($door === FALSE) {
      continue;
    }
    $door['auth'] = $live['auth'];
    $dir = $scratch . '/' . md5($alias);
    $asked = array();
    $rows = isset($main[0]) ? provision_static_ask($door, array('/'), $dir, $page, $asked) : array();
    if (!isset($asked[0])) {
      $result[$alias] = 'not-judged';
      continue;
    }
    $same = isset($rows[0])
      && $main[0][0] === $rows[0][0]
      && provision_static_ctype_family($main[0][1]) === provision_static_ctype_family($rows[0][1]);
    if ($same && $whole && $rows[0][5] === 0) {
      $same = provision_static_title_of($rows[0][2]) === $main_title
        && _provision_static_lang_of($rows[0][2]) === $main_lang;
    }
    $result[$alias] = $same ? 'same' : 'differ';
    provision_static_rmtree($dir);
    $names = array('robots.txt', 'llms.txt', 'llms-full.txt');
    $files = provision_static_ask($door, array('/robots.txt', '/llms.txt', '/llms-full.txt'), $dir, $small);
    foreach ($names as $i => $name) {
      // Only an answer that came whole is kept.
      if (!isset($files[$i]) || $files[$i][5] !== 0 || $files[$i][0] !== 200 || !is_file($files[$i][2]) || is_link($files[$i][2])) {
        continue;
      }
      $main_file = $docroot . '/' . $name;
      if (is_file($main_file) && md5_file($main_file) === md5_file($files[$i][2])) {
        continue;
      }
      if (@rename($files[$i][2], $docroot . '/' . $alias . '.' . $name)) {
        @chmod($docroot . '/' . $alias . '.' . $name, 0644);
      }
    }
    provision_static_rmtree($dir);
  }
  umask($old);
  provision_static_rmtree($scratch);
  return $result;
}

/**
 * The completeness check of a copy (check.inc), as one array.
 *
 * @param string $site_path
 *   The copy's directory.
 * @param array $live
 *   The live site's door, with 'user_list' as the copy's run had it.
 * @param string $copy_name
 *   The name the copy answers at now.
 * @param array $copy_options
 *   The copy's alias options (its basic authentication).
 * @param array $bounds
 *   provision_static_bounds().
 * @param int $deadline
 *   The Unix time the whole check holds to: the check's bound from now when
 *   0. A point there was no time for is "not-judged".
 */
function _provision_static_check($site_path, $live, $copy_name, $copy_options, $bounds, $deadline = 0) {
  _provision_static_load_engine();
  $deadline = ($deadline > 0) ? (int) $deadline : time() + (int) $bounds['check_seconds'];
  $html = $site_path . '/html';
  $index = _provision_static_record($site_path) . '/copy';
  $rules = array(
    'host' => $live['host'],
    'scheme' => $live['scheme'],
    'max_len' => (int) $bounds['max_len'],
    'max_seg' => (int) $bounds['max_seg'],
    'max_repeat' => (int) $bounds['max_repeat'],
    'user_list' => !empty($live['user_list']),
    'rows' => provision_static_rows_cap($bounds),
  );
  $check = array();
  $check['p1'] = provision_static_check_starts($index, $rules['rows']);
  $check['p2'] = provision_static_check_links($html, $index, array(), $rules, max(0, $deadline - time()));
  $copy_door = _provision_static_door($copy_name, 'http', $copy_options);
  $scratch = _provision_static_record($site_path) . '/ask-check';
  if ($copy_door === FALSE) {
    $check['p3'] = array('result' => 'not-judged', 'asked' => 0, 'differ' => 0, 'list' => array('the copy\'s name is not a host name'));
  }
  else {
    // The copy's vhost was written by a Verify that reloads nginx, and BOA
    // takes an account's vhost into nginx only once its own parser accepts
    // it. Until then the name answers with the server's catch-all page,
    // also a 200: wait for the copy's own front page, by its stored title,
    // up to a minute and within the check's time.
    $want = provision_static_title_of($html . '/index.html');
    $limits = _provision_static_ask_limits(PROVISION_STATIC_ASK_PAGE, $deadline, dirname($scratch));
    $served = FALSE;
    for ($i = 0; $i < 20 && !$served && time() < $deadline; $i++) {
      if ($i > 0) {
        sleep(3);
      }
      $rows = provision_static_ask($copy_door, array('/'), $scratch, $limits);
      $served = isset($rows[0]) && $rows[0][5] === 0 && $rows[0][0] === 200
        && provision_static_title_of($rows[0][2]) === $want;
      provision_static_rmtree($scratch);
    }
    if (!$served) {
      drush_log(dt('The copy\'s own front page is not served at @name after a minute: BOA may have left its vhost out (see /var/log/boa/ngxstore.incident.log). The comparison below reads what the name answers now.', array('@name' => $copy_name)), 'warning');
    }
    $sample = provision_static_sample($index, (int) $bounds['sample'], $rules['rows']);
    $check['p3'] = provision_static_check_sample($live, $copy_door, $sample, $scratch, $limits);
  }
  $check['p4'] = provision_static_check_tree($html, $rules);
  return $check;
}

/**
 * One line of the report: into the task log and into record/report.txt.
 *
 * @param string $format
 *   The line, the task's own words, with !name placeholders.
 * @param array $args
 *   The placeholders' values, raw. Site text in them was cut where it was
 *   read (_provision_static_site_text()). The task log takes each value
 *   escaped once (_provision_static_html()), through a ! placeholder no core
 *   escapes again; the file takes it as it is, with control characters cut.
 *   Nothing is decoded.
 */
function _provision_static_report_line($site_path, $format, $args = array(), $level = 'info') {
  $log = array();
  $plain = array();
  foreach ($args as $key => $value) {
    $value = preg_replace('/[\x00-\x1F\x7F]/', '', (string) $value);
    $log[$key] = _provision_static_html($value);
    $plain[$key] = $value;
  }
  drush_log(dt('Static copy ###---### ' . $format, $log), $level);
  $file = _provision_static_record($site_path) . '/report.txt';
  @file_put_contents($file, 'Static copy ###---### ' . strtr($format, $plain) . "\n", FILE_APPEND);
}

/**
 * Count the first column of a state file by a rule. The keys are the site's
 * text, cut.
 */
function _provision_static_count_rules($state, $name, $fold = '', $cap = 0) {
  $counts = array();
  foreach (provision_static_lines($state, $name, $cap) as $line) {
    $key = (string) strtok($line, "\t");
    if ($fold !== '') {
      $key = preg_replace($fold, '$1', $key);
    }
    $key = _provision_static_site_text($key);
    $counts[$key] = isset($counts[$key]) ? $counts[$key] + 1 : 1;
  }
  arsort($counts);
  return $counts;
}

/**
 * key=count pairs, joined.
 */
function _provision_static_pairs($counts, $max = 30) {
  $parts = array();
  foreach (array_slice($counts, 0, $max, TRUE) as $key => $count) {
    $parts[] = $key . '=' . $count;
  }
  return implode(', ', $parts);
}

/**
 * The report of a run: what was found, in numbers, and the check.
 */
function _provision_static_report($site_path, $fetch, $check, $facts, $alias_fronts, $own_404, $bounds = NULL) {
  $bounds = is_array($bounds) ? $bounds : provision_static_default_bounds();
  $cap = provision_static_rows_cap($bounds);
  $record = _provision_static_record($site_path);
  @file_put_contents($record . '/report.txt', '');
  @chmod($record . '/report.txt', 0600);
  $state = ($fetch['end'] === 'complete') ? $record . '/copy' : $record . '/state';
  $tally = provision_static_tally_read($state);
  $n = array();
  foreach (array('stored', 'bytes', 'other-host-links') as $k) {
    $n[$k] = isset($tally[$k]) ? $tally[$k] : 0;
  }
  _provision_static_report_line($site_path, 'Run: !end after !rounds rounds, !req requests and !sec seconds!cont.', array(
    '!end' => $fetch['end'],
    '!rounds' => $fetch['rounds'],
    '!req' => $fetch['requests'],
    '!sec' => $fetch['seconds'],
    '!cont' => $fetch['continued'] ? ', going on from an earlier run' : '',
  ), $fetch['end'] === 'complete' ? 'ok' : 'warning');
  _provision_static_report_line($site_path, 'Stored: !n pages and files, !mb MB.', array('!n' => $n['stored'], '!mb' => round($n['bytes'] / 1048576, 1)));
  $status = array();
  foreach ($tally as $k => $v) {
    if (strpos($k, 'status:') === 0) {
      $status[substr($k, 7)] = $v;
    }
  }
  if ($status) {
    _provision_static_report_line($site_path, 'Answers by status: !list.', array('!list' => _provision_static_pairs($status)));
  }
  $refused = _provision_static_count_rules($state, 'refused.tsv', '/^(query):.*$/', $cap);
  if ($n['other-host-links']) {
    $refused['other-host'] = $n['other-host-links'];
  }
  if (!empty($tally['answer-dropped'])) {
    $refused['answer-line'] = $tally['answer-dropped'];
  }
  if (!empty($tally['too-large'])) {
    $refused['too-large'] = $tally['too-large'];
  }
  _provision_static_report_line($site_path, 'Left out by rule: !list.', array('!list' => $refused ? _provision_static_pairs($refused) : 'nothing'));
  // Lines the engine did not write as they were read back, and answers its
  // own counter does not match: the site's header lines or a hand on the
  // run's files. Nothing of them was asked, read or stored.
  $queue_lines = isset($refused['queue-line']) ? $refused['queue-line'] : 0;
  $unsafe = isset($refused['unsafe-name']) ? $refused['unsafe-name'] : 0;
  if ($queue_lines || $unsafe || !empty($tally['answer-dropped'])) {
    _provision_static_report_line($site_path, 'Dropped and not used: !q queue lines that were not the engine\'s own, !a answer lines that did not match their request, !u stored names outside the copy.', array(
      '!q' => $queue_lines,
      '!a' => empty($tally['answer-dropped']) ? 0 : $tally['answer-dropped'],
      '!u' => $unsafe,
    ), 'warning');
  }
  $queries = array();
  foreach (provision_static_lines($state, 'refused.tsv', $cap) as $line) {
    $rule = (string) strtok($line, "\t");
    if (strpos($rule, 'query:') === 0) {
      foreach (explode(',', substr($rule, 6)) as $q) {
        $q = _provision_static_site_text($q);
        $queries[$q] = isset($queries[$q]) ? $queries[$q] + 1 : 1;
      }
    }
  }
  if ($queries) {
    arsort($queries);
    _provision_static_report_line($site_path, 'Addresses with a query left out, by parameter (filtered and sorted listings): !list.', array('!list' => _provision_static_pairs($queries, 20)));
  }
  foreach ($tally as $k => $v) {
    if (strpos($k, 'bound:') === 0) {
      _provision_static_report_line($site_path, 'Bound reached: !bound; !n links found after it were not taken.', array('!bound' => substr($k, 6), '!n' => $v), 'warning');
    }
  }
  // The fixed limits of the reader and of the run's own files.
  $limits = array(
    'limit:page-too-big' => 'pages and style sheets over 8 MB stored with no link read',
    'limit:links-per-page' => 'pages and style sheets with more than 20000 links, the rest not taken',
    'limit:forms-per-page' => 'pages with more than 20000 forms, the rest not counted',
    'limit:attrs-per-element' => 'pages with an element of more than 1000 attributes stored with no link read',
    'limit:srcset-candidates' => 'pages with a srcset list of more than 20000 candidates, the rest not taken',
    'limit:sitemap-size' => 'sitemaps or robots files read up to 50 MB',
    'limit:sitemap-links' => 'sitemaps or robots files with more than 50000 addresses, the rest not taken',
  );
  foreach ($limits as $k => $what) {
    if (!empty($tally[$k])) {
      _provision_static_report_line($site_path, 'Limit reached: !n !what.', array('!n' => $tally[$k], '!what' => $what), 'warning');
    }
  }
  foreach ($tally as $k => $v) {
    if (strpos($k, 'rows-cut:') === 0) {
      _provision_static_report_line($site_path, 'Limit reached: !file holds !cap rows; !n more were not written.', array('!file' => substr($k, 9), '!cap' => $cap, '!n' => $v), 'warning');
    }
  }
  $large = array();
  foreach (provision_static_lines($state, 'too-large.tsv', $cap) as $line) {
    $large[] = _provision_static_site_text((string) strtok($line, "\t"));
  }
  if ($large) {
    $shown = array_slice($large, 0, 30);
    _provision_static_report_line($site_path, 'Files larger than !mb MB left out: !n (!list!more). Raise the bound with static_max_file_mb to take them.', array(
      '!mb' => $bounds['max_file_mb'],
      '!n' => count($large),
      '!list' => implode('; ', $shown),
      '!more' => count($large) > count($shown) ? '; ' . (count($large) - count($shown)) . ' more in too-large.tsv' : '',
    ), 'warning');
  }
  $forms = _provision_static_count_rules($state, 'forms.tsv', '', $cap);
  if ($forms) {
    _provision_static_report_line($site_path, 'Forms found, by id and the number of pages holding each; they answer with the archive page: !list.', array('!list' => _provision_static_pairs($forms)), 'warning');
  }
  $ajax = provision_static_lines($state, 'ajax.txt', $cap);
  if ($ajax) {
    _provision_static_report_line($site_path, 'Pages whose scripts name the site\'s AJAX paths: !n (first: !first).', array('!n' => count($ajax), '!first' => _provision_static_site_text($ajax[0])), 'warning');
  }
  // A well-known starting point the site does not have (no llms.txt, no
  // sitemap) is named apart: it is asked of every site, and its absence
  // breaks nothing. Every other failed address is named, up to a bound; the
  // full list stays in record/copy/failed.tsv.
  $absent = array();
  $failed = array();
  foreach (provision_static_lines($state, 'failed.tsv', $cap) as $line) {
    $f = explode("\t", $line);
    if (isset($f[2]) && $f[2] === 'well-known' && in_array($f[1], array('204', '403', '404', '410'), TRUE)) {
      $absent[] = _provision_static_site_text($f[0]);
    }
    else {
      $failed[] = implode(' ', array_map('_provision_static_site_text', $f));
    }
  }
  if ($absent) {
    _provision_static_report_line($site_path, 'Well-known files the site does not serve: !list.', array('!list' => implode(', ', $absent)));
  }
  if ($failed) {
    $shown = array_slice($failed, 0, 30);
    $more = count($failed) - count($shown);
    _provision_static_report_line($site_path, 'Addresses that failed: !n (address, status, the page that linked it): !list!more.', array(
      '!n' => count($failed),
      '!list' => implode('; ', $shown),
      '!more' => $more > 0 ? '; ' . $more . ' more in record/copy/failed.tsv' : '',
    ), 'warning');
  }
  if ($facts['error'] === '') {
    _provision_static_report_line($site_path, 'Database: !n published nodes!cut; newest content !date; !redir.', array(
      '!n' => count($facts['nodes']),
      '!cut' => empty($facts['nodes_cut']) ? '' : ' (the list was cut at the items bound)',
      '!date' => $facts['newest'] ? date('c', $facts['newest']) : '?',
      '!redir' => $facts['redirects'] < 0 ? 'no redirect table' : $facts['redirects'] . ' redirects, which the copy does not carry',
    ));
  }
  else {
    _provision_static_report_line($site_path, 'Database not read (!why): the copy starts from the front page and the sitemap only.', array('!why' => _provision_static_site_text($facts['error'])), 'warning');
  }
  if (!$own_404) {
    _provision_static_report_line($site_path, 'The site\'s own "not found" page could not be fetched; the copy answers a missing address with a plain one.', array(), 'warning');
  }
  foreach ($alias_fronts as $alias => $verdict) {
    if ($verdict === 'differ') {
      _provision_static_report_line($site_path, 'The alias !alias answers with a different front page; the copy holds only the main name\'s pages.', array('!alias' => $alias), 'warning');
    }
    elseif ($verdict === 'not-judged') {
      _provision_static_report_line($site_path, 'The alias !alias was not asked: no time or room was left.', array('!alias' => $alias), 'warning');
    }
  }
  foreach ($check as $p => $c) {
    $what = array(
      'p1' => strtr('!count starting points asked, !missing not stored', array('!missing' => isset($c['missing']) ? $c['missing'] : 0, '!count' => isset($c['count']) ? $c['count'] : 0)),
      'p2' => strtr('links of !pages pages and style sheets lead somewhere: !n unresolved', array('!pages' => isset($c['pages']) ? $c['pages'] : 0, '!n' => isset($c['unresolved']) ? $c['unresolved'] : 0)),
      'p3' => strtr('!asked addresses answer alike at the copy and the site: !n differ', array('!asked' => isset($c['asked']) ? $c['asked'] : 0, '!n' => isset($c['differ']) ? $c['differ'] : 0)),
      'p4' => strtr('nothing outside the docroot\'s rules among !n entries: !bad found', array('!n' => isset($c['entries']) ? $c['entries'] : 0, '!bad' => isset($c['bad']) ? $c['bad'] : 0)),
    );
    _provision_static_report_line($site_path, 'Check !p: !result, !what.', array('!p' => substr($p, 1), '!result' => $c['result'], '!what' => $what[$p]), $c['result'] === 'pass' ? 'ok' : 'warning');
    foreach (array_slice($c['list'], 0, 10) as $item) {
      _provision_static_report_line($site_path, 'Check !p: !item', array('!p' => substr($p, 1), '!item' => _provision_static_site_text($item)), 'notice');
    }
  }
  _provision_static_report_line($site_path, 'A link written with the site\'s full address leads from the copy back to the live site until the copy takes the site\'s name.', array(), 'notice');
}

/**
 * Make or refresh the copy's pages: one run of the fetch, the swap of a
 * complete run, the check, the report, the record.
 *
 * Runs in the source site's context.
 *
 * @return string|false
 *   The run's end (complete, or incomplete:<bound>), FALSE with the error
 *   set when the copy could not be written.
 */
function _provision_static_run($site_path, $copy_name) {
  _provision_static_load_engine();
  // The copy's folders are proven at the start of every run, one that goes
  // on from an earlier run included; a copy folder that is gone is never
  // made again.
  foreach (array('', '/html', '/pages', '/record') as $sub) {
    if (!is_dir($site_path . $sub) || is_link($site_path . $sub)) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('@path is gone or not a folder; the run stops. Delete the copy, or make it again under a new name.', array('@path' => $site_path . $sub)));
    }
  }
  $why = _provision_static_chain_why($site_path, dirname(dirname($site_path)));
  if ($why !== '') {
    return drush_set_error('PROVISION_STATIC_UNTRUSTED', dt('Refused: @why.', array('@why' => $why)));
  }
  if (!_provision_static_task_lock($site_path)) {
    return drush_set_error('PROVISION_STATIC_BUSY', dt('Refused: another task of this copy is running.'));
  }
  $record = _provision_static_record($site_path);
  $state = $record . '/state';
  $html = $site_path . '/html';
  $next = $site_path . '/html.next';
  $bounds = provision_static_bounds(d()->uri);
  // The run's time bound counts from here: the asks before the fetch and
  // the database read spend it too.
  $deadline = time() + (int) $bounds['max_seconds'];
  $live = _provision_static_live_door(d(), $record . '/ask-door', $deadline);
  if ($live === FALSE) {
    return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('The site\'s name, or the name it redirects to, is not a host name; nothing was fetched.'));
  }
  $facts = _provision_static_db_facts(d()->site_path, $deadline, (int) $bounds['max_items']);
  $meta = _provision_static_meta_read($site_path);
  $fresh = (bool) drush_get_option('static_fresh', FALSE);
  // The pages of an incomplete run were taken by the rules it had. With the
  // site's list for /user put on or taken off since, the run starts over.
  $live['user_list'] = _provision_static_user_list(d()->uri);
  if (!$fresh && is_file($state . '/run.ini') && $live['user_list'] !== !empty($meta['user_list'])) {
    $fresh = TRUE;
    drush_log(dt('Static copy: the site\'s list of addresses for its /user pages was put on or taken off since the last run, so this run starts over.'), 'notice');
  }
  if ($fresh) {
    // At once: this run can end before its fetch starts, and the next one must
    // not go on from the old pages either.
    provision_static_rmtree($state);
  }
  // A run going on from an incomplete one keeps the time that run started:
  // the pages fetched then are as old as that.
  $continue = !$fresh && is_file($state . '/run.ini') && is_dir($next);
  $run_started = ($continue && !empty($meta['run_started'])) ? (int) $meta['run_started'] : time();
  _provision_static_meta_write($site_path, array(
    'run_started' => $run_started,
    'run_end' => 'running',
    'fetch_host' => $live['host'],
    'fetch_scheme' => $live['scheme'],
    'user_list' => $live['user_list'] ? 1 : 0,
    'db_family' => $facts['family'],
  ));
  list($pages_ok, $own_404) = _provision_static_write_pages($site_path, $live, $live['host'], $deadline);
  if (!$pages_ok) {
    return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not write the copy\'s own pages under @path.', array('@path' => $site_path . '/pages')));
  }
  drush_log(dt('Static copy: fetching @scheme://@host through this server\'s own vhost (@n published nodes from the database).', array(
    '@scheme' => $live['scheme'],
    '@host' => $live['host'],
    '@n' => count($facts['nodes']),
  )), 'ok');
  $job = $live;
  $job['next'] = $next;
  $job['state'] = $state;
  $job['bounds'] = $bounds;
  $job['seeds'] = _provision_static_seeds($facts['nodes']);
  $job['fresh'] = $fresh;
  $job['deadline'] = $deadline;
  $fetch = provision_static_fetch($job);
  $check = array();
  $alias_fronts = array();
  if ($fetch['end'] === 'complete') {
    // The run's index moves to record/copy, the staging folder into the
    // docroot's place: the docroot is never a half-written tree.
    @unlink($state . '/curl.cfg');
    provision_static_rmtree($state . '/raw');
    provision_static_rmtree($record . '/copy');
    if (!@rename($state, $record . '/copy')) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not keep the index of the run under @path.', array('@path' => $record . '/copy')));
    }
    // The aliases' asks and the check hold to the check's own bound.
    $check_deadline = time() + (int) $bounds['check_seconds'];
    $alias_fronts = _provision_static_alias_reads($site_path, $live, _provision_static_serving_aliases(d()), $next, $check_deadline);
    $old = $site_path . '/html.old';
    provision_static_rmtree($old);
    if (is_dir($html) && !@rename($html, $old)) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not move the earlier pages of the copy aside.'));
    }
    if (!@rename($next, $html)) {
      @rename($old, $html);
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not move the new pages of the copy into place.'));
    }
    provision_static_rmtree($old);
    $copy_record = provision_sitealias_get_record('@' . $copy_name);
    $check = _provision_static_check($site_path, $live, $copy_name, is_array($copy_record) ? $copy_record : array(), $bounds, $check_deadline);
  }
  $fronts = array();
  foreach ($alias_fronts as $alias => $verdict) {
    $fronts[] = $alias . ':' . $verdict;
  }
  $changes = array(
    'run_end' => $fetch['end'],
    'run_ended' => time(),
    'runs' => (isset($meta['runs']) ? (int) $meta['runs'] : 0) + 1,
    'newest_at_start' => $facts['newest'],
  );
  if ($fetch['end'] === 'complete') {
    $tally = provision_static_tally_read($record . '/copy');
    $changes['copy_made'] = $run_started;
    $changes['check_at'] = time();
    $changes['alias_fronts'] = implode(',', $fronts);
    $changes['stored'] = isset($tally['stored']) ? $tally['stored'] : 0;
    $changes['bytes'] = isset($tally['bytes']) ? $tally['bytes'] : 0;
    foreach (array('p1', 'p2', 'p3', 'p4') as $p) {
      $changes['check_' . $p] = $check[$p]['result'];
    }
  }
  _provision_static_meta_write($site_path, $changes);
  _provision_static_report($site_path, $fetch, $check, $facts, $alias_fronts, $own_404, $bounds);
  if ($fetch['end'] !== 'complete') {
    drush_log(dt('The copy is incomplete (@end): run Make static copy again to go on from where this run stopped.', array('@end' => $fetch['end'])), 'warning');
  }
  return $fetch['end'];
}

/**
 * A file a login may change, read once: a regular file and the same one its
 * path named when it was looked at, at most $max bytes. It is opened without
 * waiting (mode n), so a FIFO or a device put in its place after the look is
 * refused, never waited on.
 *
 * @return string|false
 *   Its content, or FALSE.
 */
function _provision_static_read_small($file, $max = 1048576) {
  clearstatcache(TRUE, $file);
  $l = @lstat($file);
  if ($l === FALSE || ($l['mode'] & 0170000) !== 0100000 || $l['size'] > $max) {
    return FALSE;
  }
  $h = @fopen($file, 'rbn');
  if ($h === FALSE) {
    return FALSE;
  }
  $f = @fstat($h);
  $body = FALSE;
  if ($f !== FALSE && ($f['mode'] & 0170000) === 0100000 && $f['dev'] === $l['dev'] && $f['ino'] === $l['ino'] && $f['size'] <= $max) {
    $body = (string) stream_get_contents($h, $max + 1);
    if (strlen($body) > $max) {
      $body = FALSE;
    }
  }
  fclose($h);
  return $body;
}

/**
 * The core version of a Drupal or Backdrop codebase, read from its files;
 * '' when none of them names one of the version's own characters.
 */
function _provision_static_core_version($root) {
  $docroot = function_exists('_provision_platform_real_docroot') ? _provision_platform_real_docroot($root) : $root;
  $probes = array(
    $docroot . '/core/lib/Drupal.php' => '/const\s+VERSION\s*=\s*[\'"]([^\'"]+)[\'"]/',
    $docroot . '/core/includes/bootstrap.inc' => '/define\(\s*[\'"]BACKDROP_VERSION[\'"]\s*,\s*[\'"]([^\'"]+)[\'"]/',
    $docroot . '/includes/bootstrap.inc' => '/define\(\s*[\'"]VERSION[\'"]\s*,\s*[\'"]([^\'"]+)[\'"]/',
    $docroot . '/modules/system/system.module' => '/define\(\s*[\'"]VERSION[\'"]\s*,\s*[\'"]([^\'"]+)[\'"]/',
  );
  foreach ($probes as $file => $re) {
    $body = _provision_static_read_small($file);
    if (is_string($body) && preg_match($re, $body, $m)) {
      return preg_match('/^[0-9A-Za-z.+-]{1,32}$/D', $m[1]) ? $m[1] : '';
    }
  }
  return '';
}

/**
 * Free bytes on a disk, less the margin a fetch keeps; -1 when unknown.
 */
function _provision_static_room($path) {
  _provision_static_load_engine();
  $free = @disk_free_space($path);
  if ($free === FALSE) {
    return -1;
  }
  return $free - provision_static_margin($path, provision_static_bounds(''));
}

/**
 * Refuse a command a static copy does not take, on a static context or
 * towards a static platform.
 */
function _provision_static_refuse($what, $platform = NULL) {
  $here = provision_platform_is_static(d());
  $there = FALSE;
  if (!empty($platform)) {
    $target = d('@' . ltrim($platform, '@'), FALSE, FALSE);
    $there = is_object($target) && !empty($target->root) && provision_platform_is_static($target->root);
  }
  if (!$here && !$there) {
    return TRUE;
  }
  return drush_set_error('PROVISION_STATIC_UNSUPPORTED',
    dt('@what is not available for a static copy: a copy is made by Make static copy, put in its site\'s place by Replace with static copy, and otherwise verified, backed up, disabled, enabled or deleted.', array('@what' => $what)));
}
