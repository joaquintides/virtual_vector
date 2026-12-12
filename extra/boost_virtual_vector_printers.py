# Copyright 2026 Joaquin M Lopez Munoz.
# Distributed under the Boost Software License, Version 1.0.
# (See accompanying file LICENSE_1_0.txt or copy at
# http://www.boost.org/LICENSE_1_0.txt)

import gdb
import gdb.printing
import gdb.xmethod

# Virtual allocator support: we require the virtual allocator visualizer
# class to provide two methods, boost_data(h) and boost_size(h). These are
# equivalent to the virtual allocator's data() and size() member functions,
# except that boost_data() returns a raw pointer rather than a potentially
# fancy pointer. 
# If no such visualizer is available but the virtual allocator's
# reservation_handle type is virtual_allocator<T>::reservation_handle,
# we fall back on that.

class BoostContainerVirtualAllocatorPrinter:
  def __init__(self, val):
    pass

  def to_string(self):
    return "boost::container::virtual_allocator"

  def boost_data(self, h):
    return h["data"]

  def boost_size(self, h):
    return h["size"]

class BoostContainerVirtualVectorProxy:
  def __init__(self, val):
    self.size_ = val["size_"]
    self.max_capacity_ = val["max_capacity_"]

    t = val.type.strip_typedefs()
    allocator_type = t.template_argument(1)
    base = val.cast(next(f.type for f in t.fields() if f.is_base_class))

    if any(f.is_base_class for f in base.type.fields()):
      al = base.cast(allocator_type)
    else:
      al = base["value_"]

    vis = gdb.default_visualizer(al)
    h = val["h_"]
    if (vis is None or
        not hasattr(vis, "boost_data") or
        not hasattr(vis, "boost_size")):
      tag = h.type.strip_typedefs().tag or ""
      if (tag.startswith("boost::container::virtual_allocator<") and
          tag.endswith(">::reservation_handle")):
        vis = BoostContainerVirtualAllocatorPrinter(None)
      else:
        raise gdb.GdbError(f"Unsupported virtual allocator: {al.type}")

    self.capacity_ = vis.boost_size(h)
    self.data_ = vis.boost_data(h)

  def __iter__(self):
    for n in range(int(self.size_)):
      yield (self.data_ + n).dereference()

  def __getitem__(self, n):
    if self.size_ == 0:
      raise IndexError("Container is empty")
    elif n < 0 or n >= self.size_:
      raise IndexError("Out of bounds")
    return (self.data_ + n).dereference()

class BoostContainerVirtualVectorPrinter:
  def __init__(self, val):
    self.vec = BoostContainerVirtualVectorProxy(val)

  def to_string(self):
    return (
      f"boost::container::virtual_vector with "
      f"{{size = {self.vec.size_}, capacity = {self.vec.capacity_}, "
      f"max capacity = {self.vec.max_capacity_}}}"
    )

  def display_hint(self):
    return "array"

  def children(self):
    for count, v in enumerate(self.vec):
      yield f"[{count}]", v

def boost_container_virtual_vector_build_pretty_printers():
  pp = gdb.printing.RegexpCollectionPrettyPrinter(
    "boost_container_virtual_vector")
  add_template_printer = lambda name, printer: pp.add_printer(
    name, f"^{name}<.*>$", printer)
  add_template_printer(
    "boost::container::virtual_vector",
    BoostContainerVirtualVectorPrinter)
  add_template_printer(
    "boost::container::virtual_allocator",
    BoostContainerVirtualAllocatorPrinter)
  return pp

gdb.printing.register_pretty_printer(
  gdb.current_objfile(),
  boost_container_virtual_vector_build_pretty_printers())

# https://sourceware.org/gdb/current/onlinedocs/gdb.html/Writing-an-Xmethod.html

class BoostContainerVirtualVectorSubscriptMethod(gdb.xmethod.XMethod):
  def __init__(self):
    gdb.xmethod.XMethod.__init__(self, "subscript")

  def get_worker(self, class_type, method_name):
    if method_name == "operator[]":
      value_type = class_type.template_argument(0)
      size_type = next(
        f.type for f in class_type.fields() if f.name == "size_")
      return BoostContainerVirtualVectorSubscriptWorker(value_type, size_type)

class BoostContainerVirtualVectorSubscriptWorker(gdb.xmethod.XMethodWorker):
  def __init__(self, value_type, size_type):
    self.value_type = value_type
    self.size_type = size_type

  def get_arg_types(self):
    return [self.size_type]

  def get_result_type(self, obj, index):
    return self.value_type

  def __call__(self, obj, index):
    return BoostContainerVirtualVectorProxy(obj.dereference())[int(index)]

class BoostContainerVirtualVectorMatcher(gdb.xmethod.XMethodMatcher):
  def __init__(self):
    gdb.xmethod.XMethodMatcher.__init__(
      self, "BoostContainerVirtualVectorMatcher")
    self.methods = [BoostContainerVirtualVectorSubscriptMethod()]

  def match(self, class_type, method_name):
    if not class_type.tag or not class_type.tag.startswith(
        "boost::container::virtual_vector<"):
      return None

    workers = []
    for method in self.methods:
      if method.enabled:
        worker = method.get_worker(class_type, method_name)
        if worker:
          workers.append(worker)
    return workers

gdb.xmethod.register_xmethod_matcher(
  None, BoostContainerVirtualVectorMatcher())
