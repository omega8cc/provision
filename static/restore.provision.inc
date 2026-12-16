<?php
/**
 * @file
 * Restore refused for a static copy: a refreshed copy replaces its pages
 * only when a run is complete, and a deleted site comes back from its last
 * backup by hand (see the static copies documentation).
 */

/**
 * Implements drush_hook_provision_restore_validate().
 */
function drush_provision_static_provision_restore_validate($restore_file = NULL) {
  return _provision_static_refuse('Restore');
}
