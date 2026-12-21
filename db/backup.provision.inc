<?php

function drush_db_pre_provision_backup() {
  $db = d()->service('db');
  // A site with no database server has the null service, whose every call answers FALSE.
  $load_ended = ($db instanceof Provision_Service_null) || $db->release_stale_site_login();

  // The files-only mode promises "without any DB": skip the dump entirely
  // (classic database.sql and the MyQuick tmp_expim path alike). The mode is
  // latched by the backup validate before this pre hook runs. Never skip for
  // an INTERNAL backup (the flag is set by clone/migrate/restore before
  // invoking provision-backup): their deploy needs the dump regardless of a
  // leaked mode from a concurrent panel task. The flag is the account's:
  // only this task's own flow counts (provision_internal_flow_active()).
  if (defined('SELECTED_BACKUP_MODE') && SELECTED_BACKUP_MODE === 'site_files_without_db_backup'
      && !provision_internal_flow_active()) {
    drush_log(dt('Skipping the database dump for the files-only backup mode.'), 'info');
    return;
  }
  // A dump now would read half loaded tables, and clear the store myloader reads.
  if (!$load_ended) {
    return drush_set_error('PROVISION_BACKUP_FAILED', dt('The database of this site is still being loaded by a task that did not finish: run the backup when the load has ended.'));
  }
  // Another site's database, as far as this server tells: another account
  // names it too, or this site's own login does not open it. No dump of it is
  // written anywhere. A Backup of its own and a Delete's take the files alone;
  // any other copy is made for a task that needs the dump.
  $shared = provision_db_shared_listed();
  if ($shared || provision_db_login_refused()) {
    $creds = d()->service('db')->fetch_site_credentials();
    $names = array('@db' => $creds['db_name'] === '' ? dt('of this site') : $creds['db_name']);
    $mode = defined('SELECTED_BACKUP_MODE') ? SELECTED_BACKUP_MODE : FALSE;
    if ($mode === 'backup_mysqldump_only'
        || !(provision_backup_is_own_task() || provision_task_is_top_level('provision-delete'))) {
      if ($shared) {
        return drush_set_error('PROVISION_DB_SHARED', dt("BACKUP/DATABASE @db is not copied: another account of this server names it too, so it may belong to another site.", $names));
      }
      return drush_set_error('PROVISION_DB_LOGIN_REFUSED', dt("BACKUP/DATABASE @db is not copied: this site's own login does not open it, so it may belong to another site.", $names));
    }
    // A dump a killed task left there would go into the archive.
    if (file_exists(d()->site_path . '/database.sql')) {
      drush_db_pre_provision_backup_rollback();
    }
    if ($shared) {
      drush_log(dt("BACKUP/DATABASE @db is not in this archive: another account of this server names it too, so it may belong to another site. The archive holds the site's files alone.", $names), 'warning');
      return;
    }
    drush_log(dt("BACKUP/DATABASE @db is not in this archive: this site's own login does not open it, so it may belong to another site. The archive holds the site's files alone.", $names), 'warning');
    return;
  }
  d()->service('db')->generate_dump();
}

function drush_db_pre_provision_backup_rollback() {
  provision_file()->unlink(d()->site_path . '/database.sql')
    ->succeed('Deleted mysql dump from sites directory')
    ->fail('Could not delete mysql dump from sites directory');
}

function drush_db_post_provision_backup() {
  drush_db_pre_provision_backup_rollback();
}

