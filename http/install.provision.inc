<?php


/**
 * @file
 *   Provision hooks for the install command
 */

/**
 * Implements drush_hook_COMMAND_validate().
 *
 * A host name another account's site or the server's own config serves is
 * refused before the install writes anything (http_provision_names_free()).
 */
function drush_http_provision_install_validate() {
  if (d()->type !== 'site') {
    return TRUE;
  }
  return http_provision_names_free(http_provision_site_names(d()), 'install');
}

function drush_http_provision_install() {
  d()->service('http')->create_config('site');
}

/**
 * Implementation of hook_provision_post_install
 */
function drush_http_post_provision_install() {
  d()->service('http')->parse_configs();
}

/**
 * Implementation of hook_provision_install_rollback()
 *
 * Remove the apache configs if we fail to install the site.
 */
function drush_http_provision_install_rollback() {
  d()->service('http')->delete_config('site');
}
