<?php
/**
 * @file
 * Deploy refused onto a static copies platform: an archive is deployed onto
 * the platform of its own core.
 */

/**
 * Implements drush_hook_provision_deploy_validate().
 */
function drush_provision_static_provision_deploy_validate($backup_file = NULL) {
  return _provision_static_refuse('Deploy');
}
