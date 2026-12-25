Fixed a heap use-after-free crash in ``SimpleHttpCache`` when caching a response with a ``Vary``
header after the ``LookupContext`` has been released. ``SimpleInsertContext`` now keeps an owned
copy of the request headers.
