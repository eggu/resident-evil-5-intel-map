// Retrying one slot must never replace the predecessor of a hook already exposed to another mod.
#pragma once
template<class Hook, class Exchange>
bool chain_once(Hook current, Hook hook, Hook &previous, bool &installed, Exchange exchange) {
    if (installed)
        return true;
    if (!current || current == hook)
        return false;
    previous = current; // publish the call target before the hook becomes reachable
    installed = exchange(current, hook);
    return installed;
}
