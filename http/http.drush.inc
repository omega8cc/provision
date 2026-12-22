<?php

/**
 * Implements hook_drush_init().
 */
function http_drush_init() {
  http_provision_register_autoload();
}

/**
 * Register our directory as a place to find provision classes.
 */
function http_provision_register_autoload() {
  static $loaded = FALSE;
  if (!$loaded) {
    $loaded = TRUE;
    provision_autoload_register_prefix('Provision_', dirname(__FILE__));
  }
}

/**
 * Implements hook_provision_services().
 */
function http_provision_services() {
  http_provision_register_autoload();
  return array('http' => NULL);
}

/**
 * The names broker every vhost-writing task asks first.
 */
define('HTTP_PROVISION_NAMES_BROKER', '/usr/local/bin/ngxname');

/**
 * The host names this account's own vhosts already serve.
 *
 * Read from every file in the account's vhost folder: a name served there
 * stays as the panel judges it, and is never sent to the broker.
 *
 * @return array
 *   Lowercase names as keys.
 */
function http_provision_own_vhost_names() {
  $own = array();
  $server = d('@server_master');
  $dir = (is_object($server) && is_string($server->http_vhostd_path)) ? $server->http_vhostd_path : '';
  if ($dir === '' || !is_dir($dir)) {
    return $own;
  }
  $files = @scandir($dir);
  if (!is_array($files)) {
    return $own;
  }
  foreach ($files as $file) {
    $path = $dir . '/' . $file;
    if ($file === '' || $file[0] === '.' || !is_file($path)) {
      continue;
    }
    $text = @file_get_contents($path);
    if ($text === FALSE || !preg_match_all('/\bserver_name\s+([^;{}]+);/', $text, $m)) {
      continue;
    }
    foreach ($m[1] as $list) {
      foreach (preg_split('/\s+/', trim($list)) as $name) {
        $name = rtrim(strtolower($name), '.');
        if ($name !== '') {
          $own[$name] = TRUE;
        }
      }
    }
  }
  return $own;
}

/**
 * Whether host names a task is to write into a vhost are free on this server.
 *
 * Asks the names broker, through the backend user's sudo line, about each
 * name that this account's own vhosts do not serve yet. The broker takes the
 * account from sudo and answers FREE, HELD or UNREAD for each name, nothing
 * else. A name HELD, by another account's site or by the server's own
 * config, fails the task here, before any vhost is written. A name the
 * broker could not judge (UNREAD), a broker that is missing, or one that
 * gives no answer, lets the task go on with an advisory line, which leaves
 * the task's status as it is: the panel's form asked first, and root's
 * broker log keeps what was held or not read.
 *
 * @param array $names
 *   The site's names: its name, aliases (a subdir alias by its domain) and
 *   redirect name.
 * @param string $task
 *   The task, for the messages.
 *
 * @return bool
 *   FALSE with an error set when a name is held, TRUE otherwise.
 */
function http_provision_names_free($names, $task) {
  if (drush_get_context('DRUSH_SIMULATE')) {
    return TRUE;
  }
  $own = http_provision_own_vhost_names();
  $ask = array();
  foreach ($names as $name) {
    if (!is_string($name)) {
      continue;
    }
    $name = strtolower(trim($name));
    $slash = strpos($name, '/');
    if ($slash !== FALSE) {
      $name = substr($name, 0, $slash);
    }
    $name = rtrim($name, '.');
    // the names a vhost takes, as the broker takes them; the form refuses
    // any other
    if ($name === '' || strlen($name) > 253 || isset($own[$name]) || isset($ask[$name])
      || !preg_match('/^(\*\.)?[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)*$/', $name)) {
      continue;
    }
    $ask[$name] = TRUE;
  }
  if (!$ask) {
    return TRUE;
  }
  if (!file_exists(HTTP_PROVISION_NAMES_BROKER)) {
    drush_log(dt('The @task did not ask whether its host names are free on this server: the names broker is missing.', array('@task' => $task)), 'advisory');
    return TRUE;
  }
  foreach (array_chunk(array_keys($ask), 64) as $chunk) {
    $args = array('sudo --non-interactive ' . HTTP_PROVISION_NAMES_BROKER . str_repeat(' %s', count($chunk)));
    foreach ($chunk as $name) {
      $args[] = $name;
    }
    call_user_func_array('drush_shell_exec', $args);
    $said = drush_shell_exec_output();
    $said = is_array($said) ? array_values($said) : array();
    // Drush runs it with its errors in the same output: only the answers count
    // (a line of sudo's own about the host name is no answer).
    $said = array_values(preg_grep('/^(FREE|HELD|UNREAD)$/', $said));
    $ok = (count($said) === count($chunk));
    foreach ($said as $answer) {
      if ($answer !== 'FREE' && $answer !== 'HELD' && $answer !== 'UNREAD') {
        $ok = FALSE;
      }
    }
    if (!$ok) {
      drush_log(dt('The @task could not learn whether its host names are free on this server: the names broker gave no answer.', array('@task' => $task)), 'advisory');
      continue;
    }
    foreach ($chunk as $i => $name) {
      if ($said[$i] === 'HELD') {
        return drush_set_error('PROVISION_NAME_IN_USE', dt('The domain name @name is already in use on this server. Choose another name.', array('@name' => $name)));
      }
      if ($said[$i] === 'UNREAD') {
        drush_log(dt('The @task could not check @name against every site on this server.', array('@task' => $task, '@name' => $name)), 'advisory');
      }
    }
  }
  return TRUE;
}

/**
 * The names a site's vhost serves: its name, aliases and redirect name.
 *
 * @param object $site
 *   The site's context.
 * @param string $uri
 *   The name it is to have, when that is not its own (a rename).
 *
 * @return array
 *   The names.
 */
function http_provision_site_names($site, $uri = NULL) {
  $names = array(is_null($uri) ? (string) $site->uri : $uri);
  if (isset($site->aliases) && is_array($site->aliases)) {
    $names = array_merge($names, $site->aliases);
    // A rename moves the alias that is the old name's www. counterpart (or the
    // bare one, for a www. name) to the new name's (the migrate's deploy):
    // the vhost serves that name too.
    if (!is_null($uri)) {
      $old = ltrim((string) $site->uri, '@');
      $new = ltrim((string) $uri, '@');
      $old_pair = preg_match('/^www\./', $old) ? preg_replace('/^www\./', '', $old) : 'www.' . $old;
      $new_pair = preg_match('/^www\./', $new) ? preg_replace('/^www\./', '', $new) : 'www.' . $new;
      if (in_array($old_pair, $site->aliases, TRUE)) {
        $names[] = $new_pair;
      }
    }
  }
  if (isset($site->redirection) && is_string($site->redirection) && $site->redirection !== '') {
    $names[] = $site->redirection;
  }
  return $names;
}
