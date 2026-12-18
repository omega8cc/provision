<?php
/**
 * @file
 * Log in refused for a static copy: it has no accounts.
 */

/**
 * Implements drush_hook_provision_login_reset_validate().
 */
function drush_provision_static_provision_login_reset_validate() {
  return _provision_static_refuse('Log in');
}
