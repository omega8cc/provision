<?php
/**
 * @file
 * The provision-static-rename command: a static copy takes its site's name.
 *
 * The rename leg of the cutover, run through the panel's static_rename task
 * so the site's node follows. It is the Grav rename less its backup: a copy
 * is its directory, so the rename is a move, a new context and a new vhost.
 * When it fails the copy is still whole at its temporary name.
 *
 * Unlike the Grav rename it carries the names and the access of the site it
 * replaces, read by the cutover into the copy's record: the aliases and the
 * redirection go into the new context, so the vhost the Verify renders
 * already answers at every one of them; the basic authentication is the
 * copy's since it was made. Encryption stays off here: certificates are
 * bound to names, and the panel's hook after this task writes the carried
 * encryption onto the node before the one Verify it queues.
 *
 * The copy's record says it is promoted before that Verify, so the vhost it
 * renders drops the temporary name's noindex and serves the site's own
 * robots.txt.
 */

/**
 * Implements drush_hook_COMMAND_validate() (collapsed name).
 */
function drush_provision_static_rename_validate($new_name = NULL) {
  if (d()->type !== 'site' || !provision_platform_is_static(d())) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('provision-static-rename runs on a static copy.'));
  }
  if (!_provision_static_guard()) {
    return FALSE;
  }
  if (!d()->site_enabled) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('This copy is disabled; enable it first.'));
  }
  $meta = _provision_static_meta_read(d()->site_path);
  if (empty($meta['source_uri'])) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('The copy has no record of the site it was made from.'));
  }
  if (!is_string($new_name) || $new_name === '') {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('No new name given.'));
  }
  $new_uri = strtolower(ltrim($new_name, '@'));
  if (_provision_static_host_name($new_uri) === '') {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('The name @uri is not a plausible domain name.', array('@uri' => $new_uri)));
  }
  if ($new_uri !== strtolower($meta['source_uri'])) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('A static copy takes only the name of the site it was made from, @uri.', array('@uri' => $meta['source_uri'])));
  }
  if ($new_uri === strtolower(d()->uri)) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('This copy answers at @uri already.', array('@uri' => $new_uri)));
  }
  if ($new_uri === 'hostmaster' || $new_uri === strtolower(d('@hostmaster')->uri)) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('Refusing to take the hosting front-end\'s name.'));
  }
  if (file_exists(d()->root . '/sites/' . $new_uri) || is_link(d()->root . '/sites/' . $new_uri)) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('sites/@uri already exists on the static copies platform.', array('@uri' => $new_uri)));
  }
  if (!provision_refuse_cms_on_subdir_parent(d()->platform->web_server, $new_uri, 'static copy')) {
    return FALSE;
  }
  // The name's alias: the site the copy replaces must be gone (the cutover's
  // Delete), a stale alias with no directory is removed before the save.
  if (!_provision_grav_check_new_name_alias($new_uri, 'PROVISION_STATIC_RENAME_FAILED', d()->site_path)) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_COMMAND() (collapsed name).
 */
function drush_provision_static_rename($new_name = NULL) {
  $new_uri = strtolower(ltrim($new_name, '@'));
  $new_name = '@' . $new_uri;
  $old_uri = d()->uri;
  $old_name = d()->name;
  $old_path = d()->site_path;
  $new_path = d()->root . '/sites/' . $new_uri;

  // The exit hook would write the drushrc of the old name into a directory
  // that has moved: it would make sites/<old>/ again.
  drush_set_option('provision_save_config', FALSE);

  if (!@rename($old_path, $new_path)) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('Could not move the copy @old to @new; nothing was changed.', array('@old' => $old_path, '@new' => $new_path)));
  }
  drush_set_option('static_rename_moved', TRUE);
  drush_log(dt('Moved the copy @old to @new.', array('@old' => $old_path, '@new' => $new_path)), 'ok');

  if (!_provision_grav_remove_stale_alias($new_uri, 'PROVISION_STATIC_RENAME_FAILED', $new_path)) {
    return FALSE;
  }
  _provision_static_meta_write($new_path, array('promoted' => 1, 'promoted_at' => time()));

  $options = d()->options;
  $options['uri'] = $new_uri;
  $hash_name = drush_get_option('#name') ? '#name' : 'name';
  $options[$hash_name] = $new_name;
  $options['site_path'] = $new_path;
  $options['ssl_enabled'] = 0;
  unset($options['ssl_key']);
  // The carried names: a comma list, the form an array takes on the command
  // line of the subprocess. No list leaves the site with none.
  $carry = _provision_static_carry_read($new_path);
  $aliases = implode(',', $carry['aliases']);
  $options['aliases'] = ($aliases === '') ? array() : $aliases;
  $options['redirection'] = ($carry['redirection'] !== '') ? $carry['redirection'] : 0;
  foreach ($carry['auth'] as $key => $value) {
    $options[$key] = $value;
  }
  $options['drush_aliases'] = '';
  provision_probe_new_name('static_rename_target', $new_name, d()->platform->name);
  drush_invoke_process('@none', 'provision-save', array($new_name), $options);
  drush_set_option('static_rename_saved', TRUE);

  provision_backend_invoke($new_name, 'provision-verify');
  if (drush_get_error()) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('The Verify of @new failed after the move; the rename is being rolled back.', array('@new' => $new_name)));
  }

  d()->service('http')->delete_config('site');
  d('@server_master')->service('http')->parse_configs();
  drush_invoke_process('@none', 'provision-save', array($old_name), array('delete' => TRUE));
  if (function_exists('_provision_valkey_purge_site')) {
    _provision_valkey_purge_site($old_uri);
  }
  drush_log(dt('The static copy answers at @new; its temporary name @old is retired.', array('@new' => $new_uri, '@old' => $old_uri)), 'ok');

  // Read back by the panel's hook after this task: what the site's node
  // takes before its Verify.
  drush_set_option('static_carry_aliases', $aliases);
  drush_set_option('static_carry_redirection', $carry['redirection']);
  drush_set_option('static_carry_ssl_enabled', $carry['ssl_enabled']);
  drush_set_option('static_carry_auth', empty($carry['auth']) ? 0 : 1);
}

/**
 * Implements drush_hook_COMMAND_rollback() (collapsed name).
 *
 * The Grav rename's rollback: the copy moves back to its temporary name,
 * its old vhost comes back, and what the new name acquired goes. The copy is
 * never removed from the new path unless it is back at the old one.
 */
function drush_provision_static_rename_rollback($new_name = NULL) {
  $new_uri = strtolower(ltrim($new_name, '@'));
  $new_name = '@' . $new_uri;
  $old_uri = d()->uri;
  $old_path = d()->site_path;
  $new_path = d()->root . '/sites/' . $new_uri;
  drush_set_option('provision_save_config', FALSE);

  $restored = FALSE;
  if (!drush_get_option('static_rename_moved', FALSE) || (is_dir($old_path) && !is_dir($new_path))) {
    $restored = TRUE;
  }
  elseif (is_dir($new_path) && !file_exists($old_path) && @rename($new_path, $old_path)) {
    $restored = TRUE;
    drush_log(dt('Moved the copy back to @old.', array('@old' => $old_path)), 'ok');
  }
  if (!$restored) {
    return drush_set_error('PROVISION_STATIC_RENAME_FAILED', dt('The rename failed and the copy could not be moved back: it is at @new while its context is @old. Nothing was deleted. Move the directory back by hand, or run the rename again.', array('@new' => $new_path, '@old' => $old_uri)));
  }
  _provision_static_meta_write($old_path, array('promoted' => 0, 'promoted_at' => ''));
  if (drush_get_option('static_rename_moved', FALSE)) {
    d()->service('http')->create_config('site');
    d('@server_master')->service('http')->parse_configs();
  }
  if (drush_get_option('static_rename_saved', FALSE)) {
    _provision_grav_discard_copy($new_name, NULL, '', 'static_rename_target');
    drush_invoke_process('@none', 'provision-save', array(d()->name));
  }
  drush_log(dt('provision-static-rename rolled back; the copy still answers at @old.', array('@old' => $old_uri)), 'advisory');
}
