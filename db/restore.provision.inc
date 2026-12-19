<?php

function drush_db_provision_restore_validate() {
  d()->service('db')->connect();
  return provision_db_dump_allowed('RESTORE');
}

function drush_db_post_provision_restore() {
  if (!provision_db_stays(drush_get_option('db_name', '', 'site'), 'RESTORE')) {
    d()->service('db')->destroy_site_database();
  }
  // The restored site runs on the database its deploy made. Read the site's
  // drushrc.php back, as a migrate does, so the task's result names that
  // database and the panel records it. Only after the drop: it takes the old
  // database from this context.
  provision_reload_config('site', d()->site_path . '/drushrc.php');
}

