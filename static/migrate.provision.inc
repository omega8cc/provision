<?php
/**
 * @file
 * Migrate refused for static copies, on either side (the Grav layer's
 * reasons: the generic migrate is Drupal-shaped, and an unguarded one would
 * report success having moved nothing).
 */

/**
 * Implements drush_hook_provision_migrate_validate().
 */
function drush_provision_static_provision_migrate_validate($platform = NULL) {
  return _provision_static_refuse('Migrate', $platform);
}
