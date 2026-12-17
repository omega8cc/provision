<?php
/**
 * @file
 * Delete of a static copy and of a static copies platform.
 *
 * A copy goes with its whole directory, the last backup of the site it
 * replaced included (the panel's dialog says so), after a safety backup as
 * every site Delete takes. It has no database and no files store: no store
 * is moved aside, whatever a folder of its name under the account's files
 * holds. A platform with copies on it is refused unless forced.
 */

/**
 * Implements drush_hook_provision_delete_validate().
 */
function drush_provision_static_provision_delete_validate() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (!_provision_static_guard()) {
    return FALSE;
  }
  if (d()->type !== 'platform') {
    return;
  }
  if (_provision_platform_twin() !== FALSE || drush_get_option('force', FALSE)) {
    return;
  }
  $sites = glob(d()->root . '/sites/*/record', GLOB_ONLYDIR);
  if (!empty($sites)) {
    $names = array();
    foreach ($sites as $record) {
      $names[] = basename(dirname($record));
    }
    return drush_set_error('PROVISION_STATIC_SITES_EXIST', dt('Static copies still exist on this platform (@sites); delete them first.', array('@sites' => implode(', ', $names))));
  }
}

/**
 * Implements drush_hook_pre_provision_delete().
 */
function drush_provision_static_pre_provision_delete($backup_file = NULL) {
  if (!provision_platform_is_static(d()) || d()->type !== 'site') {
    return;
  }
  if (!is_dir(d()->site_path)) {
    drush_log(dt('No directory at @path: no safety copy is taken, the site record goes.', array('@path' => d()->site_path)), 'info');
    return;
  }
  drush_set_option('force', TRUE, 'process');
  if (!empty($backup_file) && substr($backup_file, 0, 1) !== '/') {
    drush_set_error('PROVISION_DELETE_BACKUP_NAME_RELATIVE', dt('The passed backup name is a relative path, storing that in the site directory which is going to be deleted is probably not intended. Try an absolute name, or no name to let one be generated.'));
  }
  else {
    drush_invoke('provision-backup', $backup_file);
    drush_unset_option('force', 'process');
  }
}

/**
 * Implements drush_hook_provision_delete().
 */
function drush_provision_static_provision_delete() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'site') {
    drush_invoke_process('@none', 'provision-save', array(d()->name), array('delete' => TRUE));
    foreach (d()->drush_aliases as $alias) {
      drush_invoke_process('@none', 'provision-save', array($alias), array('delete' => TRUE));
    }
    drush_set_option('provision_save_config', FALSE);
    if (is_dir(d()->site_path) && !is_link(d()->site_path)) {
      _provision_static_load_engine();
      provision_static_rmtree(d()->site_path);
      clearstatcache();
      if (file_exists(d()->site_path)) {
        drush_log(dt('Could not remove all of @path; remove it by hand.', array('@path' => d()->site_path)), 'warning');
      }
    }
    _provision_client_delete_symlink();
    provision_drupal_push_site(TRUE);
  }
  elseif (d()->type === 'platform') {
    if (_provision_platform_delete_record_only()) {
      return;
    }
    drush_invoke_process('@none', 'provision-save', array(d()->name), array('delete' => TRUE));
    if ($holder = _provision_platform_plain_holder(d()->root)) {
      _provision_platform_parent_writable($holder);
    }
    _provision_recursive_delete(d()->root);
    d()->service('http')->sync(d()->root);
  }
}

/**
 * Implements drush_hook_post_provision_delete().
 */
function drush_provision_static_post_provision_delete() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'site' && function_exists('_provision_valkey_purge_site')) {
    _provision_valkey_purge_site(d()->uri);
  }
}
