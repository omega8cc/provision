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
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @example.com provision-static-copy @static.example.com @platform_static' => 'Make a static copy of example.com at static.example.com.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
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
  if (!is_dir($record) && !@mkdir($record, 0700, TRUE)) {
    return FALSE;
  }
  $meta = array_merge(_provision_static_meta_read($site_path), $changes);
  ksort($meta);
  $body = "; The record of a static copy, written by its tasks.\n";
  foreach ($meta as $key => $value) {
    if (!preg_match('/^[a-z0-9_]+$/', $key)) {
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
    if ($alias !== '' && preg_match('#^[a-z0-9][a-z0-9./-]*$#', $alias)) {
      $carry['aliases'][] = $alias;
    }
  }
  if (!empty($record['redirection']) && is_string($record['redirection'])) {
    $carry['redirection'] = strtolower($record['redirection']);
  }
  if (!empty($record['ssl_enabled'])) {
    $carry['ssl_enabled'] = (int) $record['ssl_enabled'];
  }
  foreach (array('http_basic_auth_username', 'http_basic_auth_password', 'http_basic_auth_message', 'http_basic_auth_whitelist') as $key) {
    if (isset($record[$key]) && is_string($record[$key]) && $record[$key] !== '') {
      $carry['auth'][$key] = $record[$key];
    }
  }
  $file = _provision_static_record($site_path) . '/carry.json';
  $old = umask(077);
  $ok = @file_put_contents($file . '.tmp', json_encode($carry)) !== FALSE && @rename($file . '.tmp', $file);
  umask($old);
  return $ok ? $carry : FALSE;
}

/**
 * Read record/carry.json; the empty carry when there is none.
 */
function _provision_static_carry_read($site_path) {
  $carry = array('aliases' => array(), 'redirection' => '', 'ssl_enabled' => 0, 'auth' => array());
  $file = _provision_static_record($site_path) . '/carry.json';
  if (is_file($file) && !is_link($file)) {
    $read = json_decode((string) @file_get_contents($file), TRUE);
    if (is_array($read)) {
      foreach ($carry as $key => $default) {
        if (isset($read[$key]) && gettype($read[$key]) === gettype($default)) {
          $carry[$key] = $read[$key];
        }
      }
    }
  }
  return $carry;
}

/**
 * Make the folders of a copy with their modes.
 */
function _provision_static_make_dirs($site_path) {
  $old = umask(022);
  $ok = TRUE;
  foreach (array('' => 0755, '/html' => 0755, '/pages' => 0755, '/record' => 0700) as $dir => $mode) {
    $path = $site_path . $dir;
    if (is_link($path)) {
      $ok = FALSE;
      continue;
    }
    if (!is_dir($path)) {
      $ok = @mkdir($path, $mode) && $ok;
    }
    $ok = @chmod($path, $mode) && $ok;
  }
  umask($old);
  return $ok;
}

/**
 * The no-database server a copy attaches to.
 *
 * The --new_db_server option, else the account's server whose database
 * service is "none" (the one hosting_grav makes): its alias file is read,
 * never loaded as a context. '' when there is none.
 */
function _provision_static_none_db_server() {
  $named = drush_get_option('new_db_server', '');
  if (is_string($named) && $named !== '') {
    return '@' . ltrim($named, '@');
  }
  $files = glob(drush_server_home() . '/.drush/server_*.alias.drushrc.php');
  foreach (is_array($files) ? $files : array() as $file) {
    if (is_link($file)) {
      continue;
    }
    $text = @file_get_contents($file);
    if (!is_string($text)) {
      continue;
    }
    // The panel writes no service type it holds as none, so its
    // no-database server (hosting_grav's, named none.<panel host>) has
    // no db_service_type line at all.
    $typed_none = preg_match('/[\'"]db_service_type[\'"]\s*=>\s*[\'"](?:none|NONE)[\'"]/', $text);
    $untyped = !preg_match('/[\'"](?:db|http)_service_type[\'"]\s*=>/', $text)
      && preg_match('/[\'"]remote_host[\'"]\s*=>\s*[\'"]none\./', $text);
    if ($typed_none || $untyped) {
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
  $body = @file_get_contents($file);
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
    if ($column === '') {
      $st = $db->prepare('SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = ?');
      $st->execute(array($table));
    }
    else {
      $st = $db->prepare('SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = ? AND COLUMN_NAME = ?');
      $st->execute(array($table, $column));
    }
    return (int) $st->fetchColumn() > 0;
  }
  catch (PDOException $e) {
    return FALSE;
  }
}

/**
 * What the site's database says: its published nodes' addresses, its newest
 * content date, its redirects, its size.
 *
 * Fixed SELECT statements only, with the site's own credentials. The core is
 * told by its tables: Drupal 8+ by node_field_data, Drupal 6 by url_alias.dst,
 * Drupal 7 and Backdrop by the node table.
 *
 * @return array
 *   'error' ('' or why nothing was read), 'family', 'nodes' (addresses),
 *   'newest' (a Unix time, 0 when unknown), 'redirects' (-1 when there is
 *   no redirect table), 'bytes' (the database's size), 'db_name'.
 */
function _provision_static_db_facts($site_path) {
  $facts = array('error' => '', 'family' => '', 'nodes' => array(), 'newest' => 0, 'redirects' => -1, 'bytes' => 0, 'db_name' => '');
  $creds = _provision_static_drushrc_creds($site_path);
  $facts['db_name'] = isset($creds['db_name']) ? $creds['db_name'] : '';
  $db = _provision_static_db_connect($creds);
  if (!is_object($db)) {
    $facts['error'] = (string) $db;
    return $facts;
  }
  try {
    if (_provision_static_db_has($db, 'node_field_data')) {
      $facts['family'] = 'd8';
      if (_provision_static_db_has($db, 'path_alias')) {
        $nodes = "SELECT n.nid, (SELECT a.alias FROM path_alias a WHERE a.path = CONCAT('/node/', n.nid) AND a.status = 1 ORDER BY a.id DESC LIMIT 1) FROM node_field_data n WHERE n.status = 1 AND n.default_langcode = 1";
      }
      else {
        $nodes = "SELECT n.nid, (SELECT a.alias FROM url_alias a WHERE a.source = CONCAT('/node/', n.nid) ORDER BY a.pid DESC LIMIT 1) FROM node_field_data n WHERE n.status = 1 AND n.default_langcode = 1";
      }
      $newest = 'SELECT MAX(n.changed) FROM node_field_data n WHERE n.status = 1';
      $redirects = _provision_static_db_has($db, 'redirect') ? 'SELECT COUNT(*) FROM redirect' : '';
    }
    elseif (_provision_static_db_has($db, 'url_alias', 'dst')) {
      $facts['family'] = 'd6';
      $nodes = "SELECT n.nid, (SELECT a.dst FROM url_alias a WHERE a.src = CONCAT('node/', n.nid) ORDER BY a.pid DESC LIMIT 1) FROM node n WHERE n.status = 1";
      $newest = 'SELECT MAX(n.changed) FROM node n WHERE n.status = 1';
      $redirects = _provision_static_db_has($db, 'path_redirect') ? 'SELECT COUNT(*) FROM path_redirect' : '';
    }
    elseif (_provision_static_db_has($db, 'node')) {
      // Backdrop keeps Drupal 7's node and url_alias columns; its url_alias
      // says langcode where Drupal 7's says language.
      $facts['family'] = _provision_static_db_has($db, 'url_alias', 'langcode') ? 'backdrop' : 'd7';
      $nodes = "SELECT n.nid, (SELECT a.alias FROM url_alias a WHERE a.source = CONCAT('node/', n.nid) ORDER BY a.pid DESC LIMIT 1) FROM node n WHERE n.status = 1";
      $newest = 'SELECT MAX(n.changed) FROM node n WHERE n.status = 1';
      $redirects = _provision_static_db_has($db, 'redirect') ? 'SELECT COUNT(*) FROM redirect' : '';
    }
    else {
      $facts['error'] = dt('no node table (a table prefix is not read)');
      return $facts;
    }
    foreach ($db->query($nodes)->fetchAll(PDO::FETCH_NUM) as $row) {
      if ($row[1] !== NULL && $row[1] !== '') {
        $segs = explode('/', trim($row[1], '/'));
        $facts['nodes'][] = '/' . implode('/', array_map('rawurlencode', $segs));
      }
      else {
        $facts['nodes'][] = '/node/' . (int) $row[0];
      }
    }
    $facts['newest'] = (int) $db->query($newest)->fetchColumn();
    if ($redirects !== '') {
      $facts['redirects'] = (int) $db->query($redirects)->fetchColumn();
    }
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
 *   The name asked for.
 * @param string $scheme
 *   http or https.
 * @param array $options
 *   The site's alias options, for its HTTP basic authentication.
 */
function _provision_static_door($host, $scheme, $options) {
  $port = ($scheme === 'https') ? 443 : 80;
  $auth = '';
  if (!empty($options['http_basic_auth_username']) && !empty($options['http_basic_auth_password'])) {
    $auth = $options['http_basic_auth_username'] . ':' . $options['http_basic_auth_password'];
  }
  return array(
    'host' => strtolower($host),
    'scheme' => $scheme,
    'connect' => strtolower($host) . ':' . $port . ':127.0.0.1:' . $port,
    'auth' => $auth,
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
function _provision_static_live_door($context, $scratch) {
  _provision_static_load_engine();
  $options = $context->options;
  $host = $context->uri;
  if (!empty($context->redirection) && is_string($context->redirection) && $context->redirection !== $context->uri) {
    $host = $context->redirection;
  }
  $scheme = (!empty($context->ssl_enabled) && (int) $context->ssl_enabled >= 1) ? 'https' : 'http';
  if ($scheme === 'http') {
    $rows = provision_static_ask(_provision_static_door($host, 'http', $options), array('/'), $scratch);
    provision_static_rmtree($scratch);
    if (isset($rows[0]) && $rows[0][0] >= 300 && $rows[0][0] < 400
      && stripos($rows[0][3], 'https://' . strtolower($host) . '/') === 0) {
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
    if ($alias === '' || strpos($alias, '/') !== FALSE || preg_match('/\.(?:nodns|dev|devel)\./', $alias)) {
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
function _provision_static_write_pages($site_path, $live, $site_name) {
  $pages = $site_path . '/pages';
  $scratch = _provision_static_record($site_path) . '/ask-404';
  $probe = '/__boa-static-copy-not-found-' . substr(md5(uniqid('', TRUE)), 0, 12);
  $rows = provision_static_ask($live, array($probe), $scratch);
  $body = '';
  if (isset($rows[0]) && $rows[0][0] === 404 && stripos($rows[0][1], 'text/html') === 0 && is_file($rows[0][2])) {
    $body = (string) @file_get_contents($rows[0][2]);
  }
  provision_static_rmtree($scratch);
  $own = ($body !== '');
  if (!$own) {
    $body = _provision_static_plain_404();
  }
  $old = umask(022);
  $ok = @file_put_contents($pages . '/404.html', $body) !== FALSE;
  $ok = @file_put_contents($pages . '/archive.html', _provision_static_archive_page($site_name, date('Y-m-d'))) !== FALSE && $ok;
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
 * @return array
 *   Alias => 'same' or 'differ', by the front page's status, type, title and
 *   language at the alias against the main name's.
 */
function _provision_static_alias_reads($site_path, $live, $aliases, $docroot) {
  $result = array();
  if (empty($aliases)) {
    return $result;
  }
  $scratch = _provision_static_record($site_path) . '/ask-alias';
  $main = provision_static_ask($live, array('/'), $scratch . '/main');
  $main_title = isset($main[0]) ? provision_static_title_of($main[0][2]) : '';
  $main_lang = isset($main[0]) ? _provision_static_lang_of($main[0][2]) : '';
  $old = umask(022);
  foreach ($aliases as $alias) {
    $door = $live;
    $door['host'] = $alias;
    $port = ($door['scheme'] === 'https') ? 443 : 80;
    $door['connect'] = $alias . ':' . $port . ':127.0.0.1:' . $port;
    $rows = provision_static_ask($door, array('/', '/robots.txt', '/llms.txt', '/llms-full.txt'), $scratch . '/' . md5($alias));
    $same = isset($main[0], $rows[0])
      && $main[0][0] === $rows[0][0]
      && provision_static_ctype_family($main[0][1]) === provision_static_ctype_family($rows[0][1])
      && provision_static_title_of($rows[0][2]) === $main_title
      && _provision_static_lang_of($rows[0][2]) === $main_lang;
    $result[$alias] = $same ? 'same' : 'differ';
    foreach (array(1 => 'robots.txt', 2 => 'llms.txt', 3 => 'llms-full.txt') as $i => $name) {
      if (!isset($rows[$i]) || $rows[$i][0] !== 200 || !is_file($rows[$i][2])) {
        continue;
      }
      $main_file = $docroot . '/' . $name;
      if (is_file($main_file) && md5_file($main_file) === md5_file($rows[$i][2])) {
        continue;
      }
      @rename($rows[$i][2], $docroot . '/' . $alias . '.' . $name);
    }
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
 *   The live site's door.
 * @param string $copy_name
 *   The name the copy answers at now.
 * @param array $copy_options
 *   The copy's alias options (its basic authentication).
 * @param array $bounds
 *   provision_static_bounds().
 */
function _provision_static_check($site_path, $live, $copy_name, $copy_options, $bounds) {
  _provision_static_load_engine();
  $html = $site_path . '/html';
  $index = _provision_static_record($site_path) . '/copy';
  $rules = array(
    'host' => $live['host'],
    'scheme' => $live['scheme'],
    'max_len' => (int) $bounds['max_len'],
    'max_seg' => (int) $bounds['max_seg'],
    'max_repeat' => (int) $bounds['max_repeat'],
  );
  $check = array();
  $check['p1'] = provision_static_check_starts($index);
  $check['p2'] = provision_static_check_links($html, $index, array(), $rules, $bounds['check_seconds']);
  $copy_door = _provision_static_door($copy_name, 'http', $copy_options);
  // The copy's vhost was written by a Verify that reloads nginx, and BOA
  // takes an account's vhost into nginx only once its own parser accepts
  // it. Until then the name answers with the server's catch-all page, also
  // a 200: wait for the copy's own front page, by its stored title.
  $scratch = _provision_static_record($site_path) . '/ask-check';
  $want = provision_static_title_of($html . '/index.html');
  $served = FALSE;
  for ($i = 0; $i < 20 && !$served; $i++) {
    if ($i > 0) {
      sleep(3);
    }
    $rows = provision_static_ask($copy_door, array('/'), $scratch);
    $served = isset($rows[0]) && $rows[0][0] === 200
      && provision_static_title_of($rows[0][2]) === $want;
    provision_static_rmtree($scratch);
  }
  if (!$served) {
    drush_log(dt('The copy\'s own front page is not served at @name after a minute: BOA may have left its vhost out (see /var/log/boa/ngxstore.incident.log). The comparison below reads what the name answers now.', array('@name' => $copy_name)), 'warning');
  }
  $sample = provision_static_sample($index, (int) $bounds['sample']);
  $check['p3'] = provision_static_check_sample($live, $copy_door, $sample, $scratch);
  $check['p4'] = provision_static_check_tree($html, $rules);
  return $check;
}

/**
 * One line of the report: into the task log and into record/report.txt.
 */
function _provision_static_report_line($site_path, $text, $level = 'info') {
  drush_log(dt('Static copy ###---### !text', array('!text' => $text)), $level);
  $file = _provision_static_record($site_path) . '/report.txt';
  // dt()'s @ placeholders escape for the panel's task log; the file is
  // plain text.
  @file_put_contents($file, 'Static copy ###---### ' . html_entity_decode($text, ENT_QUOTES, 'UTF-8') . "\n", FILE_APPEND);
}

/**
 * Count the first column of a state file by a rule.
 */
function _provision_static_count_rules($state, $name, $fold = '') {
  $counts = array();
  foreach (provision_static_lines($state, $name) as $line) {
    $key = (string) strtok($line, "\t");
    if ($fold !== '') {
      $key = preg_replace($fold, '$1', $key);
    }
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
function _provision_static_report($site_path, $fetch, $check, $facts, $alias_fronts, $own_404) {
  $record = _provision_static_record($site_path);
  @file_put_contents($record . '/report.txt', '');
  @chmod($record . '/report.txt', 0600);
  $state = ($fetch['end'] === 'complete') ? $record . '/copy' : $record . '/state';
  $tally = provision_static_tally_read($state);
  $n = array();
  foreach (array('stored', 'bytes', 'other-host-links') as $k) {
    $n[$k] = isset($tally[$k]) ? $tally[$k] : 0;
  }
  _provision_static_report_line($site_path, dt('Run: @end after @rounds rounds, @req requests and @sec seconds@cont.', array(
    '@end' => $fetch['end'],
    '@rounds' => $fetch['rounds'],
    '@req' => $fetch['requests'],
    '@sec' => $fetch['seconds'],
    '@cont' => $fetch['continued'] ? dt(', going on from an earlier run') : '',
  )), $fetch['end'] === 'complete' ? 'ok' : 'warning');
  _provision_static_report_line($site_path, dt('Stored: @n pages and files, @mb MB.', array('@n' => $n['stored'], '@mb' => round($n['bytes'] / 1048576, 1))));
  $status = array();
  foreach ($tally as $k => $v) {
    if (strpos($k, 'status:') === 0) {
      $status[substr($k, 7)] = $v;
    }
  }
  if ($status) {
    _provision_static_report_line($site_path, dt('Answers by status: @list.', array('@list' => _provision_static_pairs($status))));
  }
  $refused = _provision_static_count_rules($state, 'refused.tsv', '/^(query):.*$/');
  if ($n['other-host-links']) {
    $refused['other-host'] = $n['other-host-links'];
  }
  _provision_static_report_line($site_path, dt('Left out by rule: @list.', array('@list' => $refused ? _provision_static_pairs($refused) : dt('nothing'))));
  $queries = array();
  foreach (provision_static_lines($state, 'refused.tsv') as $line) {
    $rule = (string) strtok($line, "\t");
    if (strpos($rule, 'query:') === 0) {
      foreach (explode(',', substr($rule, 6)) as $q) {
        $queries[$q] = isset($queries[$q]) ? $queries[$q] + 1 : 1;
      }
    }
  }
  if ($queries) {
    arsort($queries);
    _provision_static_report_line($site_path, dt('Addresses with a query left out, by parameter (filtered and sorted listings): @list.', array('@list' => _provision_static_pairs($queries, 20))));
  }
  foreach ($tally as $k => $v) {
    if (strpos($k, 'bound:') === 0) {
      _provision_static_report_line($site_path, dt('Bound reached: @bound; @n links found after it were not taken.', array('@bound' => substr($k, 6), '@n' => $v)), 'warning');
    }
  }
  $forms = _provision_static_count_rules($state, 'forms.tsv');
  if ($forms) {
    _provision_static_report_line($site_path, dt('Forms found, by id and the number of pages holding each; they answer with the archive page: @list.', array('@list' => _provision_static_pairs($forms))), 'warning');
  }
  $ajax = provision_static_lines($state, 'ajax.txt');
  if ($ajax) {
    _provision_static_report_line($site_path, dt('Pages whose scripts name the site\'s AJAX paths: @n (first: @first).', array('@n' => count($ajax), '@first' => $ajax[0])), 'warning');
  }
  // A well-known starting point the site does not have (no llms.txt, no
  // sitemap) is named apart: it is asked of every site, and its absence
  // breaks nothing. Every other failed address is named, up to a bound; the
  // full list stays in record/copy/failed.tsv.
  $absent = array();
  $failed = array();
  foreach (provision_static_lines($state, 'failed.tsv') as $line) {
    $f = explode("\t", $line);
    if (isset($f[2]) && $f[2] === 'well-known' && in_array($f[1], array('204', '403', '404', '410'), TRUE)) {
      $absent[] = $f[0];
    }
    else {
      $failed[] = str_replace("\t", ' ', $line);
    }
  }
  if ($absent) {
    _provision_static_report_line($site_path, dt('Well-known files the site does not serve: @list.', array('@list' => implode(', ', $absent))));
  }
  if ($failed) {
    $shown = array_slice($failed, 0, 30);
    $more = count($failed) - count($shown);
    _provision_static_report_line($site_path, dt('Addresses that failed: @n (address, status, the page that linked it): @list@more.', array(
      '@n' => count($failed),
      '@list' => implode('; ', $shown),
      '@more' => $more > 0 ? dt('; @m more in record/copy/failed.tsv', array('@m' => $more)) : '',
    )), 'warning');
  }
  if ($facts['error'] === '') {
    _provision_static_report_line($site_path, dt('Database: @n published nodes; newest content @date; @redir.', array(
      '@n' => count($facts['nodes']),
      '@date' => $facts['newest'] ? date('c', $facts['newest']) : '?',
      '@redir' => $facts['redirects'] < 0 ? dt('no redirect table') : dt('@r redirects, which the copy does not carry', array('@r' => $facts['redirects'])),
    )));
  }
  else {
    _provision_static_report_line($site_path, dt('Database not read (@why): the copy starts from the front page and the sitemap only.', array('@why' => $facts['error'])), 'warning');
  }
  if (!$own_404) {
    _provision_static_report_line($site_path, dt('The site\'s own "not found" page could not be fetched; the copy answers a missing address with a plain one.'), 'warning');
  }
  foreach ($alias_fronts as $alias => $verdict) {
    if ($verdict === 'differ') {
      _provision_static_report_line($site_path, dt('The alias @alias answers with a different front page; the copy holds only the main name\'s pages.', array('@alias' => $alias)), 'warning');
    }
  }
  foreach ($check as $p => $c) {
    $what = array(
      'p1' => dt('@count starting points asked, @missing not stored', array('@missing' => isset($c['missing']) ? $c['missing'] : 0, '@count' => isset($c['count']) ? $c['count'] : 0)),
      'p2' => dt('links of @pages pages and style sheets lead somewhere: @n unresolved', array('@pages' => isset($c['pages']) ? $c['pages'] : 0, '@n' => isset($c['unresolved']) ? $c['unresolved'] : 0)),
      'p3' => dt('@asked addresses answer alike at the copy and the site: @n differ', array('@asked' => isset($c['asked']) ? $c['asked'] : 0, '@n' => isset($c['differ']) ? $c['differ'] : 0)),
      'p4' => dt('nothing outside the docroot\'s rules among @n entries: @bad found', array('@n' => isset($c['entries']) ? $c['entries'] : 0, '@bad' => isset($c['bad']) ? $c['bad'] : 0)),
    );
    _provision_static_report_line($site_path, dt('Check @p: @result, @what.', array('@p' => substr($p, 1), '@result' => $c['result'], '@what' => $what[$p])), $c['result'] === 'pass' ? 'ok' : 'warning');
    foreach (array_slice($c['list'], 0, 10) as $item) {
      _provision_static_report_line($site_path, dt('Check @p: @item', array('@p' => substr($p, 1), '@item' => $item)), 'notice');
    }
  }
  _provision_static_report_line($site_path, dt('A link written with the site\'s full address leads from the copy back to the live site until the copy takes the site\'s name.'), 'notice');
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
  $record = _provision_static_record($site_path);
  $state = $record . '/state';
  $html = $site_path . '/html';
  $next = $site_path . '/html.next';
  $bounds = provision_static_bounds(d()->uri);
  $live = _provision_static_live_door(d(), $record . '/ask-door');
  $facts = _provision_static_db_facts(d()->site_path);
  $meta = _provision_static_meta_read($site_path);
  $fresh = (bool) drush_get_option('static_fresh', FALSE);
  // A run going on from an incomplete one keeps the time that run started:
  // the pages fetched then are as old as that.
  $continue = !$fresh && is_file($state . '/run.ini') && is_dir($next);
  $run_started = ($continue && !empty($meta['run_started'])) ? (int) $meta['run_started'] : time();
  _provision_static_meta_write($site_path, array(
    'run_started' => $run_started,
    'run_end' => 'running',
    'fetch_host' => $live['host'],
    'fetch_scheme' => $live['scheme'],
    'db_family' => $facts['family'],
  ));
  list($pages_ok, $own_404) = _provision_static_write_pages($site_path, $live, $live['host']);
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
    $alias_fronts = _provision_static_alias_reads($site_path, $live, _provision_static_serving_aliases(d()), $next);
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
    $check = _provision_static_check($site_path, $live, $copy_name, is_array($copy_record) ? $copy_record : array(), $bounds);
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
  _provision_static_report($site_path, $fetch, $check, $facts, $alias_fronts, $own_404);
  if ($fetch['end'] !== 'complete') {
    drush_log(dt('The copy is incomplete (@end): run Make static copy again to go on from where this run stopped.', array('@end' => $fetch['end'])), 'warning');
  }
  return $fetch['end'];
}

/**
 * The core version of a Drupal or Backdrop codebase, read from its files.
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
    $body = @file_get_contents($file);
    if (is_string($body) && preg_match($re, $body, $m)) {
      return $m[1];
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
