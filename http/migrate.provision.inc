<?php

/**
 * Implements drush_hook_COMMAND_validate().
 *
 * A rename to a host name another account's site or the server's own config
 * serves is refused before the migrate changes anything
 * (http_provision_names_free()). A migrate that keeps the name keeps its
 * names: they are in this account's vhosts already.
 */
function drush_http_provision_migrate_validate($platform = NULL, $new_name = NULL) {
  if (d()->type !== 'site' || is_null($new_name) || $new_name == d()->name) {
    return TRUE;
  }
  $uri = ltrim((string) $new_name, '@');
  if ($uri === '' || $uri === (string) d()->uri) {
    return TRUE;
  }
  return http_provision_names_free(http_provision_site_names(d(), $uri), 'migrate');
}

function drush_http_pre_provision_migrate() {
  d()->service('http')->delete_config('site'); 
}

function drush_http_pre_provision_migrate_rollback() {
  // A failed migrate that kept the site on its target (see
  // provision_migrate_failure_outcome()) serves it from the vhost the target
  // verify wrote; the source's context in this process still names the old
  // platform, so writing it here would point the site back at a directory
  // that is gone.
  if (drush_get_option('migrate_kept_on_target', FALSE)) {
    return;
  }
  d()->service('http')->create_config('site');
}
