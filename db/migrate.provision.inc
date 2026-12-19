<?php

function drush_db_provision_migrate_validate() {
  d()->service('db')->connect();
  return provision_db_dump_allowed('MIGRATE');
}

/**
 * Remember the database the site is migrated FROM.
 *
 * The post hook drops the source database once the deploy has finished, and
 * it finds that database by re-reading the site's drushrc.php. When the
 * platform and the domain stay the same and only the database server changes,
 * that file belongs to the migrated site itself and the deploy has already
 * rewritten it with the NEW credentials, so the drop looked for the new name
 * on the old server: the old database leaked whenever the target server had
 * to pick a suffixed name, and when both servers were the same one the drop
 * took the freshly imported database instead. The credentials read here,
 * before the deploy runs, are still the source's; the password is not needed
 * to drop a database and revoke its user, so it is not kept.
 */
function drush_db_pre_provision_migrate() {
  provision_reload_config('site', d()->site_path . '/drushrc.php');
  $source = d()->service('db')->fetch_site_credentials();
  if (!empty($source['db_name'])) {
    drush_set_option('provision_migrate_source_db', array(
      'db_name' => $source['db_name'],
      'db_user' => $source['db_user'],
    ));
  }
}

// Deletes the old database credentials
function drush_db_post_provision_migrate() {
  // The source is being retired: from here a failed migrate must keep its
  // copy, which is then all that is left of the site (see the migrate
  // rollbacks' provision_remove_unfinished_target_copy()).
  drush_set_option('migrate_source_retiring', TRUE);
  provision_reload_config('site', d()->site_path . '/drushrc.php');
  $source = drush_get_option('provision_migrate_source_db', array());
  if (!is_array($source) || empty($source['db_name'])) {
    $source = d()->service('db')->fetch_site_credentials();
  }
  // Only on another database server can the migrated site's own database
  // have the old one's name.
  $server = ltrim((string) drush_get_option('new_db_server', ''), '@');
  $moved = $server !== '' && $server !== ltrim((string) d()->db_server->name, '@');
  if (!provision_db_stays($source['db_name'], 'MIGRATE', $moved ? drush_get_option('new_site_path', '') : '')) {
    d()->service('db')->destroy_site_database($source);
  }
}
