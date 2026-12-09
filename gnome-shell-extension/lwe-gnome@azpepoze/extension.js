import Clutter from 'gi://Clutter';
import Meta from 'gi://Meta';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';

// ============================
// Config
// ============================

const TITLE_PREFIX = 'lwe-gnome::';
const LOG = '[lwe-gnome]';

// ============================
// Main logic
// ============================

export default class LweGnomeExtension extends Extension {
    enable() {
        this._adopted = new Map();
        this._enableIds = [];
        this._reattaching = false;

        try {
            const displayId = global.display.connect(
                'window-created',
                (_display, win) => {
                    try {
                        let actor = null;
                        if (win && typeof win.get_compositor_private === 'function')
                            actor = win.get_compositor_private();
                        else if (win && typeof win.get_meta_window === 'function')
                            actor = win;
                        if (actor)
                            this._adopt(actor);
                    } catch (e) {
                        console.error(LOG, e);
                    }
                }
            );
            this._enableIds.push({obj: global.display, id: displayId});
        } catch (e) {
            console.error(LOG, e);
        }

        try {
            const monitorsId = Main.layoutManager.connect(
                'monitors-changed',
                () => {
                    try {
                        this._reattachAll();
                    } catch (e) {
                        console.error(LOG, e);
                    }
                }
            );
            this._enableIds.push({obj: Main.layoutManager, id: monitorsId});
        } catch (e) {
            console.error(LOG, e);
        }

        // Backgrounds are recreated on lock-screen unlock without
        // monitors-changed; a new group child means new BackgroundActors.
        try {
            const bgGroup = Main?.layoutManager?._backgroundGroup;
            if (bgGroup) {
                const childAddedId = bgGroup.connect(
                    'child-added',
                    () => {
                        try {
                            this._reattachAll();
                        } catch (e) {
                            console.error(LOG, e);
                        }
                    }
                );
                this._enableIds.push({obj: bgGroup, id: childAddedId});
            }
        } catch (e) {
            console.error(LOG, e);
        }

        try {
            for (const actor of global.get_window_actors())
                this._adopt(actor);
        } catch (e) {
            console.error(LOG, e);
        }
    }

    disable() {
        try {
            this._disconnectIds(this._enableIds);
        } catch (e) {
            console.error(LOG, e);
        }
        this._enableIds = null;

        try {
            if (this._adopted) {
                for (const actor of [...this._adopted.keys()])
                    this._release(actor, true);
            }
        } catch (e) {
            console.error(LOG, e);
        }
        this._adopted = null;
    }

    _disconnectIds(ids) {
        if (!ids)
            return;
        for (const {obj, id} of ids) {
            try {
                obj.disconnect(id);
            } catch (e) {
                // Already disconnected; nothing to do.
            }
        }
    }

    _backgroundActorFor(monitor) {
        try {
            const group = Main?.layoutManager?._backgroundGroup;
            if (!group)
                return null;
            const children = group.get_children() ?? [];
            let backgrounds = children;
            if (typeof Meta.BackgroundActor === 'function')
                backgrounds = children.filter(a => a instanceof Meta.BackgroundActor);
            if (!backgrounds.length)
                return null;

            let sawMonitor = false;
            for (const bg of backgrounds) {
                if (bg.monitor !== undefined) {
                    sawMonitor = true;
                    if (bg.monitor === monitor)
                        return bg;
                }
            }
            if (sawMonitor)
                return null;
            return backgrounds[monitor] ?? null;
        } catch (e) {
            console.error(LOG, e);
            return null;
        }
    }

    _adopt(actor) {
        try {
            if (!actor || typeof actor.get_meta_window !== 'function')
                return;
            const win = actor.get_meta_window();
            if (!win)
                return;
            const title = win.get_title() || '';
            if (!title.startsWith(TITLE_PREFIX))
                return;
            if (!this._adopted)
                this._adopted = new Map();
            if (this._adopted.has(actor))
                return;

            let monitor = 0;
            try {
                monitor = win.get_monitor();
            } catch (e) {
                monitor = 0;
            }

            const bg = this._backgroundActorFor(monitor);
            if (!bg)
                return;

            const clone = new Clutter.Clone({source: actor});
            clone.x = 0;
            clone.y = 0;
            bg.add_child(clone);

            try {
                win.minimize(global.get_current_time());
            } catch (e) {
                console.error(LOG, e);
            }
            try {
                win.skip_taskbar = true;
            } catch (e) {
                console.error(LOG, e);
            }

            const entry = {clone, win, monitor, ids: []};
            this._adopted.set(actor, entry);

            try {
                const destroyId = actor.connect('destroy', () => this._release(actor, false));
                entry.ids.push({obj: actor, id: destroyId});
            } catch (e) {
                console.error(LOG, e);
            }
            try {
                const unmanagedId = win.connect('unmanaged', () => this._release(actor, false));
                entry.ids.push({obj: win, id: unmanagedId});
            } catch (e) {
                console.error(LOG, e);
            }

            console.log(LOG, 'adopted', title);
        } catch (e) {
            console.error(LOG, e);
        }
    }

    _release(actor, restore) {
        try {
            if (!this._adopted)
                return;
            const entry = this._adopted.get(actor);
            if (!entry)
                return;
            this._adopted.delete(actor);

            this._disconnectIds(entry.ids);

            try {
                const parent = entry.clone.get_parent();
                if (parent)
                    parent.remove_child(entry.clone);
            } catch (e) {
                console.error(LOG, e);
            }
            try {
                entry.clone.destroy();
            } catch (e) {
                console.error(LOG, e);
            }

            if (restore && entry.win) {
                try {
                    entry.win.unminimize(global.get_current_time());
                } catch (e) {
                    console.error(LOG, e);
                }
            }
        } catch (e) {
            console.error(LOG, e);
        }
    }

    _reattachAll() {
        if (this._reattaching)
            return;
        this._reattaching = true;
        try {
            if (!this._adopted)
                return;
            for (const [actor, entry] of [...this._adopted]) {
                try {
                    try {
                        entry.monitor = entry.win.get_monitor();
                    } catch (e) {
                        // Keep the previous monitor index.
                    }

                    const bg = this._backgroundActorFor(entry.monitor);

                    // The old clone may already be destroyed with its
                    // parent background; always start from a fresh one.
                    if (entry.clone) {
                        try {
                            const parent = entry.clone.get_parent();
                            if (parent)
                                parent.remove_child(entry.clone);
                        } catch (e) {
                            console.error(LOG, e);
                        }
                        try {
                            entry.clone.destroy();
                        } catch (e) {
                            console.error(LOG, e);
                        }
                        entry.clone = null;
                    }

                    if (bg) {
                        const clone = new Clutter.Clone({source: actor});
                        clone.x = 0;
                        clone.y = 0;
                        bg.add_child(clone);
                        entry.clone = clone;
                    }
                } catch (e) {
                    console.error(LOG, e);
                }
            }
        } catch (e) {
            console.error(LOG, e);
        } finally {
            this._reattaching = false;
        }
    }
}
