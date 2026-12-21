<?php

/**
 * @file
 *   Provision hooks for the verify command
 */

/**
 * Implements drush_hook_COMMAND_validate().
 *
 * A verify writes the site's vhost with every name the panel holds for it:
 * an alias or redirect name another account's site or the server's own
 * config serves is refused before it is written (http_provision_names_free()).
 * Names this account's vhosts serve already pass as they are.
 */
function drush_http_provision_verify_validate() {
  if (d()->type !== 'site') {
    return TRUE;
  }
  return http_provision_names_free(http_provision_site_names(d()), 'verify');
}
