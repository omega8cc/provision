<?php
/**
 * @file
 * Provision hooks for the provision backup command (TXP layer).
 *
 * Fork of backdrop/backup.provision.inc with the TXP exclusion constants and
 * ONE deliberate divergence: TXP archives are NEVER dereferenced (no tar -h in
 * ANY mode, and the /data/conf/dereference_backups.conf opt-in is ignored).
 * A TXP site's content dirs are real directories (no per-account store
 * symlinking), so every mode is self-contained without -h; the only symlinks
 * in scope are the four load-bearing admin core links, and dereferencing
 * those bakes the shared core into every archive and restores dir-over-symlink
 * states. No cloaking dance either: TXP config.php always carries
 * literal credentials (the BOA golden rule), nothing to uncloak.
 */

// Volatile-only exclusions for files-carrying modes.
const PROVISION_TXP_BACKUP_EXCLUDED_DIRECTORIES = array(
  './tmp',
);

// mysqldump-only mode: exclude the bulky per-site content dirs; NEVER
// './private' (config.php lives there — the Drupal-layer SQLDUMP list would
// silently strip the site's credentials from every DB-mode backup).
const PROVISION_TXP_BACKUP_EXCLUDED_DIRECTORIES_SQLDUMP = array(
  './tmp',
  './public/files',
  './public/images',
  './public/themes',
);

/**
 * Make sure the site is installed and enabled and the target is valid.
 */
function drush_provision_txp_provision_backup_validate($backup_file = NULL) {
  if (!provision_platform_is_txp(d())) {
    return;
  }
  // Reload the persisted db creds NOW: the db service's pre hook dumps via
  // fetch_site_credentials() before any of our other hooks run, and an empty
  // context means "FAIL no db_name" — a silently dump-less backup.
  _provision_txp_ensure_db_creds_loaded();
  // Latches SELECTED_BACKUP_MODE (and AEGIR_BACKUP_MODE_CTRL_READ) for the
  // whole process; the return value is intentionally unused here.
  provision_backup_mode_resolve();

  // One-shot consume of the frontend's mode ctrl file, ONLY when this process
  // actually read it: otherwise a stale file from a dead task is inherited by
  // the next flow -- e.g. a Clone's internal backup silently built in
  // "database only" mode, producing a copy with no files at all. Mirrors the
  // shared/Backdrop layers, which the union guard turns off for TXP.
  if (defined('AEGIR_BACKUP_MODE_CTRL_READ') && defined('AEGIR_BACKUP_MODE_CTRL')
    && file_exists(AEGIR_BACKUP_MODE_CTRL)) {
    @unlink(AEGIR_BACKUP_MODE_CTRL);
  }

  if (!is_dir(d()->platform->server->backup_path)) {
    return drush_set_error('PROVISION_BACKUP_PATH_NOT_FOUND',
      dt('Backup path @path does not exist.', array('@path' => d()->platform->server->backup_path)));
  }

  if ($backup_file) {
    if (provision_file()->exists($backup_file)->status()) {
      drush_set_error('PROVISION_BACKUP_ALREADY_EXISTS', dt('Back up file @path already exists.', array('@path' => $backup_file)));
    }
    else {
      drush_log(dt('Backing site up to @path.', array('@path' => $backup_file)), 'info');
      drush_set_option('backup_file', $backup_file);
    }
  }

  if (!$backup_file) {
    $suggested = drush_provision_txp_provision_backup_suggest_filename();
    drush_set_option('backup_file', $suggested);
  }

  // A Backup task of its own must not fill the filesystem its archive goes
  // to; a task's safety copy is that task's to size (as in the Drupal layer).
  if (provision_backup_is_own_task() && !provision_copy_task_space_preflight('backup')) {
    return FALSE;
  }
}

/**
 * Suggest the backup filename (mirrors the shared naming + suffix logic).
 */
function drush_provision_txp_provision_backup_suggest_filename() {
  $backup_mode = provision_backup_mode_resolve();
  $mounted_arch = "/data/disk/arch";
  $mounted_bak = d()->platform->server->backup_path;

  if (is_link($mounted_arch) || is_link($mounted_bak)) {
    if ($backup_mode == 'backup_mysqldump_only' ||
      $backup_mode == 'site_files_without_db_backup' ||
      $backup_mode == 'site_files_with_mysqldump') {
      $suffix = drush_get_option('provision_backup_suffix', '.tar.gz');
    }
    else {
      $suffix = drush_get_option('provision_backup_suffix', '.tar.zst');
    }
  }
  elseif (!provision_is_hostmaster_site()) {
    $suffix = drush_get_option('provision_backup_suffix', '.tar.gz');
  }
  else {
    $suffix = drush_get_option('provision_backup_suffix', '.tar');
  }

  $backup_path = d()->platform->server->backup_path;
  $suggested = $backup_path . '/' . d()->uri . '-' . date("Ymd.His", time()) . $suffix;
  // Collision loop (dropped from the precedent in round 2): two backups of one
  // site inside the same second would otherwise silently overwrite the first.
  $count = 0;
  while (is_file($suggested)) {
    $count++;
    $suggested = $backup_path . '/' . d()->uri . '-' . date("Ymd.His", time()) . '_' . $count . $suffix;
  }
  return $suggested;
}

/**
 * Back up the site directory (DB dump already inside via the db service).
 */
function drush_provision_txp_provision_backup() {
  if (!provision_platform_is_txp(d())) {
    return;
  }
  $backup_file = drush_get_option('backup_file');
  drush_log(dt("Adding sites directory to !backup_file", array('!backup_file' => $backup_file)), 'backup');

  // No remote web tier on BOA: the Drupal-layer helper that syncs a site's
  // files back from a remote web server (provision_drupal_fetch_site) syncs
  // the Drupal-shaped paths, none of which a Textpattern site has, so it is
  // not called here. Remote web servers are out of scope for foreign-CMS
  // sites; the archive is built from this box.

  $olddir = getcwd();
  if (!chdir(d()->site_path)) {
    return drush_set_error('PROVISION_BACKUP_PATH_NOT_FOUND', dt('cannot change directory to %dir', array('%dir' => d()->site_path)));
  }

  $backup_mode = provision_backup_mode_resolve();

  // Tag excluded dirs per existing directory, clearing stale tags first,
  // those of the other modes too (a leftover tag silently shrinks every
  // future backup). No store is ever packed in place of a link here, and a
  // folder behind a link gets no tag: the archive keeps the link.
  $own_dirs = drush_provision_txp_provision_backup_get_exclusion_dirs(!empty($backup_mode) ? $backup_mode : NULL);
  provision_backup_clear_left_tags(d()->site_path, array(), array_merge(
    PROVISION_TXP_BACKUP_EXCLUDED_DIRECTORIES_SQLDUMP,
    PROVISION_TXP_BACKUP_EXCLUDED_DIRECTORIES,
    drush_provision_txp_provision_backup_get_exclusion_dirs()
  ), $own_dirs);
  $exclusion_dirs = provision_backup_walked_dirs(d()->site_path, $own_dirs, array());
  $failed_tags = array();
  foreach ($exclusion_dirs as $exclusion_dir) {
    $exclusion_tag = $exclusion_dir . '/exclude.tag';
    if (is_file($exclusion_tag)) {
      @unlink($exclusion_tag);
    }
    if (!@touch($exclusion_tag)) {
      $failed_tags[] = $exclusion_tag;
    }
  }
  if (!empty($failed_tags)) {
    drush_log(dt('Could not write the backup exclusion tags (@tags); the archive may include directories that are normally excluded', array('@tags' => implode(', ', $failed_tags))), 'warning');
  }

  // Strip stray special files at the source (poisoned-archive protection,
  // same rationale as the Drupal layer). cwd is the site dir; -xdev + no -L
  // never follows the admin core symlinks.
  $strip_specials = 'find . -xdev \( -type b -o -type c -o -type p -o -type s \) -print -delete 2>/dev/null';
  if (drush_shell_exec($strip_specials)) {
    $stripped_specials = drush_shell_exec_output();
    if (!empty($stripped_specials)) {
      foreach ($stripped_specials as $stray_special) {
        drush_log(dt("BACKUP/STRIP removed stray special file from site dir before archiving: @f", array('@f' => $stray_special)), 'warning');
      }
    }
  }

  // ALWAYS preserve symlinks (see the file header): plain cpf in every mode.
  $command_base = "tar cpf";
  $command_arguments = " %s --exclude-tag=exclude.tag";

  if (substr($backup_file, -2) == 'gz') {
    $command = $command_base . 'z' . $command_arguments;
  }
  elseif (substr($backup_file, -3) == 'bz2') {
    $command = $command_base . 'j' . $command_arguments;
  }
  elseif (substr($backup_file, -2) == 'xz') {
    $command = $command_base . 'J' . $command_arguments;
  }
  elseif (substr($backup_file, -3) == 'lz4') {
    $command = "tar -c -p -I lz4 -f" . $command_arguments;
  }
  elseif (substr($backup_file, -3) == 'zst') {
    $command = "tar -c -p -I zstd -f" . $command_arguments;
  }
  else {
    $command = $command_base . $command_arguments;
  }
  $command .= ' .';
  $result = drush_shell_exec($command, $backup_file);
  // Captured now: any later shell call overwrites Drush's last-output buffer.
  $tar_output = drush_shell_exec_output();

  // Remove the tags; a stuck tag silently shrinks later backups — say so.
  $stale_tags = array();
  foreach ($exclusion_dirs as $exclusion_dir) {
    $exclusion_tag = $exclusion_dir . '/exclude.tag';
    if (!is_file($exclusion_tag)) {
      continue;
    }
    @unlink($exclusion_tag);
    if (is_file($exclusion_tag)) {
      $stale_tags[] = $exclusion_tag;
    }
  }
  if (!empty($stale_tags)) {
    drush_log(dt('Could not remove the backup exclusion tags (@tags) - a stale tag would silently shrink later backups; remove exclude.tag by hand', array('@tags' => implode(', ', $stale_tags))), 'warning');
  }

  $size = filesize($backup_file);
  drush_set_option('backup_file_size', $size);

  chdir($olddir);

  if (!$result) {
    // tar's own words, the same way the deploy-side extraction reports them;
    // a forced run tolerates the failure, so its lines are warnings.
    $forced = drush_get_option('force', FALSE);
    $first_line = provision_log_tar_output($tar_output, 'Backup archive error', $forced ? 'warning' : 'error');
    if (!$forced) {
      $reason = ($first_line === '') ? '' : dt(' (@first)', array('@first' => $first_line));
      drush_set_error('PROVISION_BACKUP_FAILED', dt("Could not back up sites directory for Textpattern") . $reason);
    }
  }
}

/**
 * The exclusion lists (TXP constants; alter hook honoured like the others).
 */
function drush_provision_txp_provision_backup_get_exclusion_dirs($backup_mode = NULL) {
  if ($backup_mode == 'backup_mysqldump_only') {
    return PROVISION_TXP_BACKUP_EXCLUDED_DIRECTORIES_SQLDUMP;
  }
  $directories = PROVISION_TXP_BACKUP_EXCLUDED_DIRECTORIES;
  drush_command_invoke_all_ref('provision_backup_exclusions_alter', $directories);
  return $directories;
}

function drush_provision_txp_post_provision_backup() {
  if (!provision_platform_is_txp(d())) {
    return;
  }
  drush_log(dt('Backed up site up to @path.', array('@path' => drush_get_option('backup_file'))), 'success');

  // Non-internal modeless (MyQuick) backups: rotate tmp_expim into the dated
  // per-site dump dir — the dated DB retention every other CMS gets; a stale
  // tmp_expim left behind would feed a LATER clone/migrate fast-import with
  // the wrong database. Only this backup's own dump, and never inside this
  // task's internal flow (provision_expim_store_is_mine()).
  $backup_path = d('@server_master')->backup_path;
  if (!provision_internal_flow_active()) {
    $backup_mode = provision_backup_mode_resolve();
    if (empty($backup_mode)) {
      $aegir_root = d('@server_master')->aegir_root;
      $oct_db_dirx = $backup_path . '/tmp_expim';
      $oct_db_test = $oct_db_dirx . '/metadata';
      $uri_db_dirz = $backup_path . '/' . d()->uri . '_sql_dump_backup_' . date("Ymd.His", time());
      $enable_myquick = $aegir_root . '/static/control/MyQuick.info';
      if (is_file($enable_myquick) && is_file($oct_db_test) && provision_expim_store_is_mine()) {
        provision_file()->switch_paths($oct_db_dirx, $uri_db_dirz)
          ->succeed('Moving the Post-DB-Backup @path1 to @path2 was successful.')
          ->fail('Moving the Post-DB-Backup @path1 to @path2 has failed.');
        if (is_dir($uri_db_dirz)) {
          _provision_recursive_delete($oct_db_dirx);
          provision_expim_unmark_store();
          drush_log(dt("MyQuick tmp_expim dir removed in drush_provision_txp_post_provision_backup @var", array('@var' => $oct_db_dirx)), 'info');
        }
      }
    }
  }
  provision_expim_unlock('dump');

  if (d()->client_name) {
    $backup_dir = d()->server->clients_path . '/' . d()->client_name . '/backups';
    provision_file()->create_dir($backup_dir, dt('Client backup directory for @client', array('@client' => d()->client_name)), 0750);
    provision_file()->symlink(drush_get_option('backup_file'), $backup_dir . '/' . basename(drush_get_option('backup_file')))
      ->succeed('Created symlink @path to @target')
      ->fail('Could not create symlink @path to @target: @reason');
  }
}

function drush_provision_txp_provision_backup_rollback() {
  if (!provision_platform_is_txp(d())) {
    return;
  }
  // tmp_expim is ACCOUNT-SHARED, not per-site: deleting it unconditionally
  // (round-2 behaviour) destroyed a concurrent clone/migrate's in-flight dump,
  // and destroyed dumps this command never created (e.g. a validate-time
  // "backup file already exists" abort). Mirror the precedent instead: act
  // only on a modeless run of OURS that produced an archive, and PRESERVE the
  // dump by rotating it to a dated dir rather than deleting it.
  $backup_file = drush_get_option('backup_file');
  $backup_mode = provision_backup_mode_resolve();
  if (empty($backup_mode) && $backup_file && is_file($backup_file)) {
    $backup_path = d('@server_master')->backup_path;
    $aegir_root = d('@server_master')->aegir_root;
    $oct_db_dirx = $backup_path . '/tmp_expim';
    $oct_db_test = $oct_db_dirx . '/metadata';
    $enable_myquick = $aegir_root . '/static/control/MyQuick.info';
    if (is_file($enable_myquick) && is_file($oct_db_test) && provision_expim_store_is_mine()) {
      $uri_db_dirz = $backup_path . '/' . d()->uri . '_sql_dump_rollback_' . date("Ymd.His", time());
      provision_file()->switch_paths($oct_db_dirx, $uri_db_dirz)
        ->succeed('Moving the rollback DB dump @path1 to @path2 was successful.')
        ->fail('Moving the rollback DB dump @path1 to @path2 has failed.');
      if (is_dir($uri_db_dirz)) {
        _provision_recursive_delete($oct_db_dirx);
        provision_expim_unmark_store();
        drush_log(dt("MyQuick tmp_expim dir rotated in drush_provision_txp_provision_backup_rollback @var", array('@var' => $uri_db_dirz)), 'info');
      }
    }
  }
  provision_expim_unlock('dump');
  if ($backup_file && provision_file()->exists($backup_file)->status()) {
    provision_file()->unlink($backup_file)
      ->succeed('Removed stale backup file @path')
      ->fail('Could not remove stale backup file @path');
  }
}
