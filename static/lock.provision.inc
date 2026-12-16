<?php
/**
 * @file
 * Lock of a static copies platform: it holds no code to lock.
 */

/**
 * Implements drush_hook_provision_lock().
 */
function drush_provision_static_provision_lock() {
  if (!provision_platform_is_static(d())) {
    return;
  }
}
