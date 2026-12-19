<?php
/**
 * @file
 * The provision-static-copy command: make or refresh a static copy.
 *
 * Runs on the SOURCE site (a Drupal or Backdrop site), with no bootstrap of
 * it: the copy is made from what the site's own vhost answers a visitor
 * without a login, and from fixed reads of its database with its own
 * credentials. The site itself is not changed.
 *
 * The first run makes the copy's directory and context at a temporary name
 * on the static platform and verifies it, which renders the copy's vhost (no
 * search engine indexes it there). A later run on the same name refreshes
 * the copy: it goes on from an incomplete run, or starts over after a
 * complete one. Either way the docroot changes only when a run is complete.
 *
 * An incomplete run (a bound reached, a fetch killed under load) is a task
 * that succeeds with a warning: what it fetched is kept for the next run, and
 * the cutover refuses the copy until a run is complete.
 */

/**
 * Implements drush_hook_COMMAND_validate() (collapsed name).
 */
function drush_provision_static_copy_validate($new_name = NULL, $platform = NULL) {
  if (d()->type !== 'site') {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('provision-static-copy must run on a site context.'));
  }
  if (provision_platform_is_foreign_cms(d())) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('A static copy is made of a Drupal or Backdrop site; this site is a static copy, a Grav site or a Textpattern site.'));
  }
  if (function_exists('provision_is_hostmaster_site') && provision_is_hostmaster_site()) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('Refusing to copy the hosting front-end.'));
  }
  if (!d()->site_enabled) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('This site is disabled: a disabled site answers with the disabled page, which is all a copy would hold. Enable it first.'));
  }
  foreach ((array) d()->aliases as $alias) {
    if (strpos((string) $alias, '/') !== FALSE) {
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('This site answers at a subdirectory address (@alias); a static copy of such a site is not made.', array('@alias' => $alias)));
    }
  }
  if (_provision_static_hosts_subdirs(d()->uri)) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('Other sites answer at subdirectory addresses of @uri; its static copy would leave them without a parent. Move them first.', array('@uri' => d()->uri)));
  }

  if (!is_string($platform) || $platform === '') {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('No static copies platform given.'));
  }
  $target = d('@' . ltrim($platform, '@'), FALSE, FALSE);
  if (!is_object($target) || $target->type !== 'platform' || !provision_platform_is_static($target->root)) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('@platform is not a static copies platform.', array('@platform' => $platform)));
  }
  $why = _provision_static_platform_why($target->root);
  if ($why !== '') {
    return drush_set_error('PROVISION_STATIC_UNTRUSTED', dt('@platform is not a trusted static copies platform: @why.', array('@platform' => $platform, '@why' => $why)));
  }

  if (!is_string($new_name) || $new_name === '') {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('No name given for the copy.'));
  }
  $new_uri = strtolower(ltrim($new_name, '@'));
  if (!preg_match('/^[a-z0-9]([a-z0-9.-]*[a-z0-9])?$/D', $new_uri) || strpos($new_uri, '..') !== FALSE) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('The name @uri is not a plausible domain name.', array('@uri' => $new_uri)));
  }
  if ($new_uri === strtolower(d()->uri) || in_array($new_uri, array_map('strtolower', (array) d()->aliases), TRUE)) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('The copy needs a name of its own; @uri is a name of this site.', array('@uri' => $new_uri)));
  }
  if ($new_uri === 'hostmaster' || $new_uri === strtolower(d('@hostmaster')->uri)) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('Refusing to take the hosting front-end\'s name.'));
  }

  // The copy of this site already at that name is refreshed; anything else
  // at the name is refused, except a stale alias whose directories are gone.
  $copy_path = $target->root . '/sites/' . $new_uri;
  $why = _provision_static_chain_why($copy_path, $target->root);
  if ($why !== '') {
    return drush_set_error('PROVISION_STATIC_UNTRUSTED', dt('Refused: @why.', array('@why' => $why)));
  }
  $meta = _provision_static_meta_read($copy_path);
  if (!empty($meta)) {
    if (!isset($meta['source_uri']) || $meta['source_uri'] !== d()->uri) {
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('@uri is a static copy of another site; choose another name.', array('@uri' => $new_uri)));
    }
    if (!empty($meta['promoted'])) {
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('@uri has replaced its site already.', array('@uri' => $new_uri)));
    }
    $record = provision_sitealias_get_record('@' . $new_uri);
    if (empty($record) || !isset($record['root']) || rtrim($record['root'], '/') !== rtrim($target->root, '/')) {
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('The copy at @path has no context of its own on this platform; delete the directory or choose another name.', array('@path' => $copy_path)));
    }
    drush_set_option('static_refresh_mode', TRUE);
  }
  else {
    if (file_exists($copy_path) || is_link($copy_path)) {
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('sites/@uri already exists on the static copies platform; choose another name.', array('@uri' => $new_uri)));
    }
    if (!function_exists('_provision_grav_check_new_name_alias')) {
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('The provision tree is incomplete (its Grav layer is missing).'));
    }
    if (!_provision_grav_check_new_name_alias($new_uri, 'PROVISION_STATIC_COPY_REFUSED')) {
      return FALSE;
    }
    if (!provision_refuse_cms_on_subdir_parent($target->web_server, $new_uri, 'static copy')) {
      return FALSE;
    }
    if (_provision_static_none_db_server() === '') {
      if ((string) drush_get_option('new_db_server', '') !== '') {
        return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('@server is not a server with the "none" database service; a static copy is attached to one.', array('@server' => (string) drush_get_option('new_db_server', ''))));
      }
      return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('No server with the "none" database service is known; a static copy is attached to it. Verify the panel\'s Grav support first.'));
    }
  }

  _provision_static_load_engine();
  if (provision_static_curl() === '') {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('curl is not installed at @paths.', array('@paths' => str_replace(' ', ' or ', PROVISION_STATIC_CURL_PATHS))));
  }
  // An answer cut off by a limit is told by curl's exit code per transfer,
  // and from 8.4.0 on the file bound stops an answer of unknown size too.
  $curl = provision_static_curl_version();
  if ($curl === '' || version_compare($curl, PROVISION_STATIC_CURL_MIN, '<')) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('curl @min or newer is needed at @path (found @v): an older one cannot hold a file to the file bound. Nothing was made.', array(
      '@min' => PROVISION_STATIC_CURL_MIN,
      '@path' => provision_static_curl(),
      '@v' => $curl === '' ? dt('no version') : $curl,
    )));
  }
  if (!class_exists('DOMDocument')) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('The PHP of the task has no DOM extension; the links of a page cannot be read.'));
  }
  $room = _provision_static_room($target->root);
  if ($room !== -1 && $room <= 0) {
    return drush_set_error('PROVISION_STATIC_COPY_REFUSED', dt('The disk of the static copies platform has no room above the free space a copy keeps.'));
  }
}

/**
 * Implements drush_hook_COMMAND() (collapsed name).
 */
function drush_provision_static_copy($new_name = NULL, $platform = NULL) {
  $new_uri = strtolower(ltrim($new_name, '@'));
  $new_name = '@' . $new_uri;
  $platform = '@' . ltrim($platform, '@');
  $target = d($platform);
  $copy_path = $target->root . '/sites/' . $new_uri;
  // The exit hook writes the drushrc of the context the command ran in, which
  // is the source's: nothing of it changes here.
  drush_set_option('provision_save_config', FALSE);

  if (!drush_get_option('static_refresh_mode', FALSE)) {
    provision_probe_new_name('static_copy_target', $new_name, $platform);
    if (!_provision_grav_remove_stale_alias($new_uri, 'PROVISION_STATIC_COPY_FAILED')) {
      return FALSE;
    }
    drush_set_option('static_copy_made', TRUE);
    if (!_provision_static_make_dirs($copy_path)) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not make the folders of the copy at @path.', array('@path' => $copy_path)));
    }
    $meta = array(
      'source_uri' => d()->uri,
      'source_name' => d()->name,
      'source_nid' => (string) drush_get_option('static_source_nid', ''),
      'source_platform' => d()->platform->name,
      'source_root' => d()->root,
      'source_db' => '',
      'created' => time(),
      'promoted' => 0,
      'runs' => 0,
    );
    $creds = _provision_static_drushrc_creds(d()->site_path);
    if (isset($creds['db_name'])) {
      $meta['source_db'] = $creds['db_name'];
    }
    if (!_provision_static_meta_write($copy_path, $meta)) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not write the record of the copy.'));
    }

    // The copy's context: a site of the static platform on the no-database
    // server, with none of the source's names or encryption. It keeps the
    // source's client and basic authentication: a site closed by a password
    // stays closed at the copy's name too.
    $options = array(
      'context_type' => 'site',
      'uri' => $new_uri,
      'platform' => $platform,
      'server' => '@server_master',
      'db_server' => _provision_static_none_db_server(),
      'root' => $target->root,
      'site_path' => $copy_path,
      'language' => 'en',
      'profile' => 'static',
      'install_method' => 'static',
      'redirection' => 0,
      'ssl_enabled' => 0,
    );
    $hash_name = drush_get_option('#name') ? '#name' : 'name';
    $options[$hash_name] = $new_name;
    if (!empty(d()->client_name)) {
      $options['client_name'] = d()->client_name;
    }
    $source_options = d()->options;
    foreach (array('http_basic_auth_username', 'http_basic_auth_password', 'http_basic_auth_message', 'http_basic_auth_whitelist') as $key) {
      if (isset($source_options[$key]) && is_string($source_options[$key]) && $source_options[$key] !== '') {
        $options[$key] = $source_options[$key];
      }
    }
    drush_invoke_process('@none', 'provision-save', array($new_name), $options);
    drush_set_option('static_copy_saved', TRUE);
    provision_backend_invoke($new_name, 'provision-verify');
    if (drush_get_error()) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('The Verify of the copy @name failed; the copy is being removed.', array('@name' => $new_name)));
    }
    drush_log(dt('Made the copy @name on @platform.', array('@name' => $new_name, '@platform' => $platform)), 'ok');
  }
  else {
    drush_log(dt('Refreshing the copy @name.', array('@name' => $new_name)), 'ok');
    if (!_provision_static_carry_refresh($copy_path, provision_sitealias_get_record(d()->name))) {
      return drush_set_error('PROVISION_STATIC_COPY_FAILED', dt('Could not write what carries over into the copy\'s record; the copy stays as it was.'));
    }
  }

  $end = _provision_static_run($copy_path, $new_uri);
  if ($end === FALSE) {
    return FALSE;
  }
  // Read back by the panel's post hook for the site page's summary.
  drush_set_option('static_copy_name', $new_uri);
  drush_set_option('static_copy_end', $end);
}

/**
 * Implements drush_hook_COMMAND_rollback() (collapsed name).
 *
 * A first run that fails takes back what it made: the directory, the vhost
 * this task wrote, the context. A failed refresh leaves the copy as it was:
 * its docroot changes only at a complete run's swap.
 */
function drush_provision_static_copy_rollback($new_name = NULL, $platform = NULL) {
  if (drush_get_option('static_refresh_mode', FALSE) || !drush_get_option('static_copy_made', FALSE)) {
    return;
  }
  $new_uri = strtolower(ltrim($new_name, '@'));
  $platform = '@' . ltrim($platform, '@');
  $target = d($platform, FALSE, FALSE);
  if (!is_object($target) || empty($target->root)) {
    return;
  }
  $copy_path = $target->root . '/sites/' . $new_uri;
  if (is_dir($copy_path) && !is_link($copy_path)) {
    _provision_static_load_engine();
    provision_static_rmtree($copy_path);
  }
  _provision_grav_discard_copy('@' . $new_uri, $platform, '', 'static_copy_target');
  drush_log(dt('provision-static-copy rolled back; @uri was removed.', array('@uri' => $new_uri)), 'advisory');
}
