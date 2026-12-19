<?php

function drush_db_provision_clone_validate() {
  d()->service('db')->connect();
  return provision_db_dump_allowed('CLONE');
}
