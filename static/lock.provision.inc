<?php
/**
 * @file
 * Lock of a static copies platform: it holds no code to lock.
 */

/**
 * Implements drush_hook_COMMAND_validate().
 */
function drush_provision_static_provision_lock_validate() {
  if (!_provision_static_guard()) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_provision_lock().
 */
function drush_provision_static_provision_lock() {
  if (!provision_platform_is_static(d())) {
    return;
  }
}
