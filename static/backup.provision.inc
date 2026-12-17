<?php
/**
 * @file
 * Backup of a static copy: an archive of its directory, record included.
 *
 * A copy has no database, so every mode that carries files is the same
 * archive, and the mode that carries only a dump is refused. The archive
 * never follows a link (a copy holds none) and leaves out the staging
 * folder and the state of an incomplete run, which the next run starts
 * again from. It leaves out the last backup of a site the copy replaced
 * (record/last-backup-*.tar.gz) too: that archive is a backup already, and
 * every backup of the copy would hold it again, the Delete's safety backup
 * included. Its note and its composer.lock stay.
 */

/**
 * Implements drush_hook_provision_backup_validate().
 */
function drush_provision_static_provision_backup_validate($backup_file = NULL) {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (!_provision_static_guard()) {
    return FALSE;
  }
  if (d()->type !== 'site') {
    return;
  }
  if (!is_dir(d()->platform->server->backup_path)) {
    return drush_set_error('PROVISION_BACKUP_PATH_NOT_FOUND');
  }
  $backup_mode = provision_backup_mode_resolve();
  if (defined('AEGIR_BACKUP_MODE_CTRL_READ') && defined('AEGIR_BACKUP_MODE_CTRL') && file_exists(AEGIR_BACKUP_MODE_CTRL)) {
    @unlink(AEGIR_BACKUP_MODE_CTRL);
  }
  if ($backup_mode == 'backup_mysqldump_only') {
    return drush_set_error('PROVISION_STATIC_UNSUPPORTED', dt('A static copy has no database: back it up in a mode that carries its files.'));
  }
  if ($backup_file) {
    if (provision_file()->exists($backup_file)->status()) {
      return drush_set_error('PROVISION_BACKUP_ALREADY_EXISTS', dt('Back up file @path already exists.', array('@path' => $backup_file)));
    }
    drush_set_option('backup_file', $backup_file);
  }
  else {
    $path = d()->platform->server->backup_path;
    $suggested = $path . '/' . d()->uri . '-' . date('Ymd.His') . '.tar.gz';
    $count = 0;
    while (is_file($suggested)) {
      $count++;
      $suggested = $path . '/' . d()->uri . '-' . date('Ymd.His') . '_' . $count . '.tar.gz';
    }
    drush_set_option('backup_file', $suggested);
  }
  if (provision_backup_is_own_task() && !provision_copy_task_space_preflight('backup')) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_provision_backup().
 */
function drush_provision_static_provision_backup() {
  if (!provision_platform_is_static(d()) || d()->type !== 'site') {
    return;
  }
  $backup_file = drush_get_option('backup_file');
  drush_log(dt('Adding the static copy to @file', array('@file' => $backup_file)), 'backup');
  if (!is_dir(d()->site_path) || is_link(d()->site_path)) {
    return drush_set_error('PROVISION_BACKUP_PATH_NOT_FOUND', dt('No static copy at @path.', array('@path' => d()->site_path)));
  }
  if (substr($backup_file, -4) === '.zst') {
    $tar = 'tar -c -p -I zstd -f %s';
  }
  else {
    $tar = 'tar -c -p -z -f %s';
  }
  $kept = glob(d()->site_path . '/record/last-backup-*.tar.gz');
  if (is_array($kept) && $kept) {
    drush_log(dt('The archive leaves out the last backup of the replaced site (@file): it is a backup already.', array('@file' => implode(', ', array_map('basename', $kept)))), 'notice');
  }
  $command = 'cd %s && ' . $tar . ' --exclude=./html.next --exclude=./html.old --exclude=./record/state \'--exclude=./record/ask-*\' \'--exclude=./record/last-backup-*.tar.gz\' .';
  $result = drush_shell_exec($command, d()->site_path, $backup_file);
  $output = drush_shell_exec_output();
  if (is_file($backup_file)) {
    drush_set_option('backup_file_size', filesize($backup_file));
  }
  if (!$result) {
    $first = function_exists('provision_log_tar_output') ? provision_log_tar_output($output, 'Backup archive error', 'error') : '';
    return drush_set_error('PROVISION_BACKUP_FAILED', dt('Could not back up the static copy') . (($first === '') ? '' : dt(' (!first)', array('!first' => _provision_static_html(_provision_static_site_text($first))))));
  }
}

/**
 * Implements drush_hook_post_provision_backup().
 */
function drush_provision_static_post_provision_backup() {
  if (!provision_platform_is_static(d()) || d()->type !== 'site') {
    return;
  }
  drush_log(dt('Backed up site up to @path.', array('@path' => drush_get_option('backup_file'))), 'success');
  if (d()->client_name) {
    $backup_dir = d()->server->clients_path . '/' . d()->client_name . '/backups';
    provision_file()->create_dir($backup_dir, dt('Client backup directory for @client', array('@client' => d()->client_name)), 0750);
    provision_file()->symlink(drush_get_option('backup_file'), $backup_dir . '/' . basename(drush_get_option('backup_file')))
      ->succeed('Created symlink @path to @target')
      ->fail('Could not create symlink @path to @target: @reason');
  }
}

/**
 * Implements drush_hook_provision_backup_rollback().
 */
function drush_provision_static_provision_backup_rollback() {
  if (!provision_platform_is_static(d()) || d()->type !== 'site') {
    return;
  }
  $backup_file = drush_get_option('backup_file');
  if ($backup_file && is_file($backup_file)) {
    provision_file()->unlink($backup_file)
      ->succeed('Removed unfinished backup file @path')
      ->fail('Could not remove unfinished backup file @path');
  }
}
