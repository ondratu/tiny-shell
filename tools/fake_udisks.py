#!/usr/bin/env python3
"""A UDisks2 that tells of two USB sticks, for tools/screenshots.sh.

It owns org.freedesktop.UDisks2 on the bus of DBUS_SYSTEM_BUS_ADDRESS and
answers GetManagedObjects only: the plugin of the removable media reads the
drives from it. Nothing is mounted or changed.
"""
import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

ROOT = "/org/freedesktop/UDisks2"


def props(**items):
    return dbus.Dictionary(items, signature="sv")


def drive(vendor, model, size):
    return {"org.freedesktop.UDisks2.Drive": props(
        Vendor=vendor, Model=model, Size=dbus.UInt64(size),
        CanPowerOff=dbus.Boolean(True), Ejectable=dbus.Boolean(False),
        Removable=dbus.Boolean(True), ConnectionBus="usb")}


def volume(drive_name, label, size, mount=None):
    points = [dbus.ByteArray(mount.encode() + b"\0")] if mount else []
    return {
        "org.freedesktop.UDisks2.Block": props(
            Drive=dbus.ObjectPath(ROOT + "/drives/" + drive_name), IdLabel=label,
            IdType="vfat", Size=dbus.UInt64(size), HintSystem=dbus.Boolean(False),
            HintIgnore=dbus.Boolean(False), ReadOnly=dbus.Boolean(False)),
        "org.freedesktop.UDisks2.Filesystem": props(
            MountPoints=dbus.Array(points, signature="ay")),
    }


OBJECTS = {
    ROOT + "/drives/ultra": drive("SanDisk", "Ultra", 32000000000),
    ROOT + "/block_devices/sdb1": volume("ultra", "PHOTOS", 31000000000,
                                         "/run/media/anna/PHOTOS"),
    ROOT + "/drives/traveler": drive("Kingston", "DataTraveler", 64000000000),
    ROOT + "/block_devices/sdc1": volume("traveler", "BACKUP", 64000000000),
}


class Manager(dbus.service.Object):
    @dbus.service.method("org.freedesktop.DBus.ObjectManager",
                         out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(self):  # noqa: N802 (the name of the D-Bus method)
        return OBJECTS


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus()
name = dbus.service.BusName("org.freedesktop.UDisks2", bus)
manager = Manager(bus, ROOT)
GLib.MainLoop().run()
