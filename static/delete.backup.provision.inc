<?php
/**
 * @file
 * Delete of a static copy's backups, as for any site.
 */

/**
 * Implements drush_hook_COMMAND_validate().
 */
function drush_provision_static_provision_backup_delete_validate() {
  if (!_provision_static_guard()) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_provision_backup_delete().
 */
function drush_provision_static_provision_backup_delete($backup) {
  if (!provision_platform_is_static(d())) {
    return;
  }
  foreach (explode(',', $backup) as $filename) {
    provision_file()->unlink($filename)
      ->succeed('Removed backup file @path')
      ->fail('Could not remove backup file @path');
  }
}

/**
 * Implements drush_hook_post_provision_backup_delete().
 */
function drush_provision_static_post_provision_backup_delete($backup) {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->client_name) {
    $backup_dir = d()->server->clients_path . '/' . d()->client_name . '/backups';
    foreach (explode(',', $backup) as $filename) {
      provision_file()->unlink($backup_dir . '/' . basename($filename))
        ->succeed('Deleted backup symlink @path');
    }
  }
}
