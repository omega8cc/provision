<?php
/**
 * @file
 * Clone refused for static copies, on either side: a copy is made by Make
 * static copy, and a site cloned onto a static copies platform would be a
 * Drupal tree nothing there serves.
 */

/**
 * Implements drush_hook_provision_clone_validate().
 */
function drush_provision_static_provision_clone_validate($new_name = NULL, $platform = NULL) {
  return _provision_static_refuse('Clone', $platform);
}
