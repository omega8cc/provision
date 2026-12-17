<?php
/**
 * @file
 * Disable of a static copy: the stock disabled vhost renders in its place
 * (provision_static_provision_config_load_templates() leaves a disabled
 * site to it).
 */

/**
 * Implements drush_hook_COMMAND_validate().
 */
function drush_provision_static_provision_disable_validate() {
  if (!_provision_static_guard()) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_pre_provision_disable().
 */
function drush_provision_static_pre_provision_disable($backup_file = NULL) {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type == 'site') {
    d()->site_enabled = FALSE;
  }
}

/**
 * Implements drush_hook_post_provision_disable().
 */
function drush_provision_static_post_provision_disable() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type == 'site') {
    d()->write_alias();
  }
}
