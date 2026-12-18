<?php
/**
 * @file
 * Install refused on a static copies platform: a copy is made by Make
 * static copy, never installed.
 */

/**
 * Implements drush_hook_provision_install_validate().
 */
function drush_provision_static_provision_install_validate() {
  return _provision_static_refuse('Install');
}
